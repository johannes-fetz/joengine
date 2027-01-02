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
#include "jo/tate.h"
#include "jo/tools.h"
#include "jo/malloc.h"
#include "jo/colors.h"
#include "jo/vdp1_command_pipeline.h"
#include "jo/sprites.h"
#include "jo/fs.h"
#include "jo/math.h"
#include "jo/list.h"
#include "jo/input.h"
#include "jo/time.h"
#include "jo/3d.h"
#include "jo/render_to_image.h"
#include "jo/profile.h"
#include "jo/dsp.h"
#include "jo/vdp2.h"
#include "dsp_xform.h"
#include "internal/core.h"
#include "internal/vdp1_command_pipeline.h"
#include "internal/sprites.h"
#include "internal/3d.h"
#include "internal/profile.h"
#ifdef JO_PC
static int                                  jo_pc_projection_width_2(void) { return (__jo_screen.width_2); }
# define __jo_screen                        __jo_3d_screen
#endif

#ifdef JO_COMPILE_WITH_3D_SUPPORT

extern jo_picture_definition        __jo_sprite_pic[JO_MAX_SPRITE];
extern jo_texture_definition        __jo_sprite_def[];
extern bool                         __jo_sprite_end_codes[];
extern unsigned short               __jo_sprite_mean_color[];
extern jo_sprite_attributes         __jo_sprite_attributes;
/* The quads of the sprites drawn in 3D (see jo_3d_create_sprite_quad()): the table allocated with the first quad, freed with
   the last one (4 bytes per sprite in each program before, for the few games that draw sprites in 3D) */
jo_3d_quad                          **__jo_sprite_quad = JO_NULL;
static int                          __jo_sprite_quad_count = 0;

/*
** Coordinate system: X to the right, Y down, Z into the screen.
** A matrix stores the image of the X, Y and Z axes (m[0], m[1], m[2]) and the
** translation (m[3]): out = x * m[0] + y * m[1] + z * m[2] + m[3].
*/

/*
** INTERNAL MACROS
*/
# define JO_3D_MATRIX_STACK_DEPTH           (20)
/** @brief Points of a mesh drawn by the master CPU at most (16 bytes each in the high work RAM, see jo_engine_makefile) */
#ifndef JO_3D_MAX_VERTICES
# define JO_3D_MAX_VERTICES                 (2048)
#endif
_Static_assert(JO_3D_MAX_VERTICES >= 64 && JO_3D_MAX_VERTICES <= 65535, "JO_3D_MAX_VERTICES: 64 to 65535");
# define JO_3D_CURRENT_MATRIX               (__jo_3d_matrix_stack[__jo_3d_matrix_level])
/** @brief Lighting: neutral brightness level (gouraud table index) */
# define JO_3D_LIGHT_NEUTRAL_LEVEL          (16)
/** @brief Lighting: maximum brightness level */
# define JO_3D_LIGHT_MAX_LEVEL              (31)
/** @brief RGB component mask (5 bits) */
# define JO_3D_RGB_COMPONENT_MASK           (0x1f)
/** @brief Scale tolerance to consider that a matrix has a uniform scale (squared, Q16.16) */
# define JO_3D_UNIFORM_SCALE_TOLERANCE      (0x100)
/** @brief Clipping: margin around the screen used to clip the polygons that are clipped anyway (pixels). The VDP1 also spends time on
 *  the pixels outside of the screen: a clipped polygon is cut at the edges of the screen */
# define JO_3D_CLIP_MARGIN                  (2)
/** @brief Clipping: a vertex is "very far" outside of the screen when |x| or |y| > z * 2^shift (view space) */
# define JO_3D_FAR_OUTSIDE_SHIFT            (7)
/** @brief Screen position (pixels from the left or the top) beyond which a vertex is very far outside of the screen: its view
 *  space position is kept (the assembly loop checks the projected position, see __jo_3d_transform_loop()) */
# define JO_3D_FAR_LIMIT                    (16384)
/** @brief Clipping: maximum vertices of a clipped polygon (4 + 1 per plane) */
# define JO_3D_CLIP_MAX_VERTICES            (12)
/** @brief A textured polygon seen as a thin line (the ground at a grazing angle: its 4 corners nearly on a line of the screen)
 *  is drawn as a polygon of the mean color of its texture (known for the textures with smaller copies, see
 *  jo_3d_set_texture_mipmaps()), as thin as it (see jo_3d_emit_sliver()). The VDP1 drew its lines from the edge A-D to the
 *  edge B-C: for such a polygon both edges lie along the line, each of the lines went along the whole line (about its
 *  length squared pixels: 22 000 pixels for 400 seen on a hilly ground, 10 to 20 % of the pixels of the frame; measured
 *  in Mednafen: 0.4 ms of VDP1 time per frame, 0.8 ms at the 95th percentile, for 0.5 ms of each CPU, the test of
 *  the assembly loop). The extent of the polygon on the screen (pixels, along the diagonals) and the width under which it
 *  is a line (pixels: twice its area / the extent, the mean width of the strip; wider, flat bands were seen on the hills).
 *  Test: JO_TEST_NO_SLIVER draws them as they are (the test of the assembly loop stays) */
# define JO_3D_SLIVER_EXTENT                (64)
# define JO_3D_SLIVER_WIDTH                 (4)
/** @brief The widest strip drawn for such a polygon (pixels). A quad folded on the screen (the ground over a crest: 2 of
 *  its edges cross, its area is the difference of its 2 halves) passes the test of the mean width with a wide strip: a
 *  flat rectangle was seen on the crests. Wider, the polygon is drawn as it is. (8 pixels: a long polygon with a pattern
 *  seen from afar, the red and white curb of a road, became a flat band of its mean color for a frame now and then) */
# define JO_3D_SLIVER_MAX_WIDTH             (JO_DIV_BY_2(JO_3D_SLIVER_WIDTH))
/** @brief A part of a subdivided polygon partly out of the screen that is at least this big on the screen (pixels) is cut
 *  along the lines of its tile where it leaves the screen (see jo_3d_crop_part()): the VDP1 spends its time on the pixels
 *  out of the screen too (the parts of a road under the bottom of the screen were a fourth of the pixels of a frame;
 *  Mednafen doesn't count them). The margin (pixels) kept out of the screen. Test: -DJO_3D_CROP_EXTENT=9999
 *  for no cut, to compare on the console */
# ifndef JO_3D_CROP_EXTENT
#  define JO_3D_CROP_EXTENT                 (96)
# endif
# define JO_3D_CROP_MARGIN                  (4)
/** @brief Clipping: sets of gouraud tables of the clipped polygons, used by the frames in turn. The VDP1 draws the previous frame
 *  (and with the dual CPU support, the slave CPU copies the previous frame while the VDP1 draws the frame before it) */
#ifdef JO_COMPILE_WITH_DUAL_CPU_SUPPORT
# define JO_3D_CLIP_GOURAUD_SETS            (3)
#else
# define JO_3D_CLIP_GOURAUD_SETS            (2)
#endif
/** @brief Clipping: gouraud tables of the parts of the clipped polygons, per frame */
# define JO_3D_CLIP_GOURAUD_TABLES          (JO_VDP1_CLIP_GOURAUD_TABLE_COUNT / JO_3D_CLIP_GOURAUD_SETS)
/** @brief All the commands available in the frame */
# define JO_3D_RESERVE_ALL_COMMANDS         (0xFFFF)
/** @brief The center of the projection of a window in its local coordinates (see jo_3d_window_clip()) */
# define JO_3D_WINDOW_CX(W)                 ((W)->center_x - (W)->origin_x)
# define JO_3D_WINDOW_CY(W)                 ((W)->center_y - (W)->origin_y)
/** @brief Outcode of a vertex: left of the screen */
# define JO_3D_CODE_LEFT                    (1 << 0)
/** @brief Outcode of a vertex: right of the screen */
# define JO_3D_CODE_RIGHT                   (1 << 1)
/** @brief Outcode of a vertex: above the screen */
# define JO_3D_CODE_TOP                     (1 << 2)
/** @brief Outcode of a vertex: below the screen */
# define JO_3D_CODE_BOTTOM                  (1 << 3)
/** @brief Outcode of a vertex: outside of the screen */
# define JO_3D_CODE_SCREEN                  (JO_3D_CODE_LEFT | JO_3D_CODE_RIGHT | JO_3D_CODE_TOP | JO_3D_CODE_BOTTOM)
/** @brief Outcode of a vertex: outside of the guard band (the polygon is clipped) */
# define JO_3D_CODE_GUARD                   (1 << 4)
/** @brief Outcode of a vertex: behind the near plane (the polygon is clipped) */
# define JO_3D_CODE_NEAR                    (1 << 5)
/** @brief Outcode of a vertex: x and y are the view space position (not projected) */
# define JO_3D_CODE_VIEW                    (1 << 6)

/** @brief The commands of the assembly polygon loop can be finished after it: the light at the vertices, the fog (see
 *  jo_3d_finish_commands()) */
#if defined(JO_COMPILE_WITH_3D_FOG_SUPPORT) || defined(JO_COMPILE_WITH_3D_SMOOTH_LIGHT_SUPPORT)
# define JO_3D_FINISH_COMMANDS
#endif

/** @brief 32 bits word of a VDP1 command (may alias a jo_vdp1_command) */
typedef unsigned int                        __attribute__((may_alias)) jo_3d_command_word;

/** @brief Matrix: 3 axes and the translation (internal usage) */
typedef jo_fixed                            jo_3d_matrix[4][3];

/** @brief Outcode bits of a transformed vertex */
# define JO_3D_CODE_MASK                    (0x7F)

/** @brief Copy a matrix (12 words: without the checks and the call of jo_memcpy(), a matrix is pushed for each object)
 *  @param dst Destination
 *  @param src Source
 */
static  __jo_force_inline void              jo_3d_copy_matrix(jo_fixed (* const dst)[3], const jo_fixed (* const src)[3])
{
    register int                            i;

#pragma GCC unroll 4
    for (JO_ZERO(i); i < 4; ++i)
    {
        dst[i][0] = src[i][0];
        dst[i][1] = src[i][1];
        dst[i][2] = src[i][2];
    }
}

/** @brief Transformed vertex (internal usage): 8 bytes, 2 per cache line. The screen position is packed as in a VDP1
 *  command, the outcode is in the low bits of the depth (the depth loses 1/512 unit). The view space position of a vertex
 *  behind the near plane or very far outside of the screen (JO_3D_CODE_VIEW) is in the parallel array of the CPU
 *  (jo_3d_cpu_context.view, same index), or given by the caller for the vertices built by the subdivision */
typedef struct
{
    int                                     xy;     // Screen position: x in the high 16 bits, y in the low 16 bits
    jo_fixed                                zc;     // View space depth (bits 31 to 7) and outcode JO_3D_CODE_xxx (bits 6 to 0)
}                                           jo_3d_vertex;

/** @brief View space position of a vertex behind the near plane or very far outside of the screen (internal usage) */
typedef struct
{
    jo_fixed                                x;
    jo_fixed                                y;
}                                           jo_3d_view_position;

/** @brief Screen position of a transformed vertex */
# define JO_3D_VERTEX_X(V)                  ((V)->xy >> 16)
# define JO_3D_VERTEX_Y(V)                  ((int)(short)(V)->xy)
/** @brief Depth of a transformed vertex (its outcode removed) */
# define JO_3D_VERTEX_Z(V)                  ((V)->zc & ~JO_3D_CODE_MASK)
/** @brief Outcode of a transformed vertex */
# define JO_3D_VERTEX_CODE(V)               ((unsigned int)(V)->zc & JO_3D_CODE_MASK)
/** @brief Screen position packed as in a VDP1 command */
# define JO_3D_PACK_XY(X, Y)                (((int)(X) << 16) | ((int)(Y) & 0xFFFF))

/** @brief Set a transformed vertex
 *  @param v Vertex
 *  @param x Screen position
 *  @param y Screen position
 *  @param z Depth
 *  @param code Outcode
 */
static  __jo_force_inline void              jo_3d_set_vertex(jo_3d_vertex * const v, const int x, const int y, const jo_fixed z, const unsigned int code)
{
    v->xy = JO_3D_PACK_XY(x, y);
    v->zc = (z & ~JO_3D_CODE_MASK) | (jo_fixed)code;
}

/** @brief View space position of a vertex of a CPU (JO_3D_CODE_VIEW), from its index */
# define JO_3D_VIEW_POSITION(CTX, V)        (&(CTX)->view[(V) - (CTX)->vertices])

/*
** The code run for each object drawn: the functions below, each one in a section of its own that the linker script puts at
** an offset from an address aligned on a way of the cache of the SH-2 (1 KB, 64 sets of 4 lines). The offsets spread the
** lines that run for each object: 2 lines of this code in a set at most for the slave CPU, 3 for the master CPU, the other
** ways left to the data and to the code of the game. Left where the compiler puts them, some sets had 5 lines of this
** code or more: the CPUs reloaded up to 23 lines for each object (20 cycles a line for the slave CPU), and the result
** changed by 10 % with the place of any function of the program. A function that grows over the next offset moves the
** ones after it (the link never fails).
*/
#ifdef JO_PC
# define JO_3D_HOT_CODE(SLOT)
#else
# define JO_3D_HOT_CODE(SLOT)               __attribute__((aligned(JO_SH2_CACHE_LINE_SIZE), section(".text.jo_hot." #SLOT)))
# define JO_3D_HOT_OFFSET(SLOT, OFFSET)     __asm__("    .global ___jo_hot_offset_" #SLOT "\n    .set ___jo_hot_offset_" #SLOT ", " #OFFSET "\n")
JO_3D_HOT_OFFSET(00, 0x30);  /* kept_view_get */
JO_3D_HOT_OFFSET(01, 0x250);  /* push_matrix */
JO_3D_HOT_OFFSET(02, 0x320);  /* draw_ranges_from */
JO_3D_HOT_OFFSET(03, 0x510);  /* matrix_rotate */
JO_3D_HOT_OFFSET(04, 0x660);  /* loop_lit */
JO_3D_HOT_OFFSET(05, 0x860);  /* polygon_loop */
JO_3D_HOT_OFFSET(06, 0x1360);  /* transform_loop */
JO_3D_HOT_OFFSET(07, 0x1530);  /* batch_mesh */
JO_3D_HOT_OFFSET(08, 0x1960);  /* rotate_rows */
JO_3D_HOT_OFFSET(09, 0x1AA0);  /* take_back */
JO_3D_HOT_OFFSET(10, 0x1F70);  /* slave_job */
JO_3D_HOT_OFFSET(11, 0x2390);  /* shared_draw_with */
JO_3D_HOT_OFFSET(12, 0x27B0);  /* transform_vertices */
JO_3D_HOT_OFFSET(13, 0x2A00);  /* draw_polygons */
#endif

/*
** The data read for each object drawn, at fixed places too. The stacks of the CPUs are at fixed addresses (the one of the
** slave CPU in the sets 51 to 59 of its cache for an object, the one of the master CPU in the sets 41 to 53): the work
** structures, the contexts, the first transformed points and the matrices of each CPU get the other sets, one line in
** a set. With the code above, 3 lines of the engine in a set at most for the slave CPU: one way is left to the mesh
** of the game wherever it is. (SLOT: the sections of the work area in their order; OFFSET: bytes from a multiple of
** 1 KB.)
*/
#ifdef JO_PC
# define JO_3D_HOT_DATA(SLOT)
# define JO_3D_HOT_CONTEXT(SLOT)
#else
# define JO_3D_HOT_DATA(SLOT)               __attribute__((section("JO_WORK_HOT." #SLOT)))
# define JO_3D_HOT_CONTEXT(SLOT)            __attribute__((aligned(JO_SH2_CACHE_LINE_SIZE), section(".data.jo_hot." #SLOT)))
# define JO_3D_HOT_DATA_OFFSET(SLOT, OFFSET) __asm__("    .global ___jo_hot_data_offset_" #SLOT "\n    .set ___jo_hot_data_offset_" #SLOT ", " #OFFSET "\n")
JO_3D_HOT_DATA_OFFSET(00, 0x000);   /* the work structures of the 2 CPUs, one after the other */
JO_3D_HOT_DATA_OFFSET(01, 0x2B0);   /* slave CPU: its settings and its matrix */
JO_3D_HOT_DATA_OFFSET(02, 0x360);   /* master CPU: the state of its matrices and of the shared list */
JO_3D_HOT_DATA_OFFSET(03, 0x1A0);   /* master CPU: the stack of matrices */
JO_3D_HOT_DATA_OFFSET(04, 0x000);   /* slave CPU: the transformed points */
JO_3D_HOT_DATA_OFFSET(05, 0x210);   /* master CPU: the transformed points */
JO_3D_HOT_DATA_OFFSET(06, 0x260);   /* master CPU: the view kept for the meshes drawn one by one */
JO_3D_HOT_DATA_OFFSET(context, 0x0C0);  /* the contexts of the slave CPU then of the master CPU, in the initialized data */
#endif

/*
** GLOBALS
*/
static jo_3d_matrix                         __jo_3d_matrix_stack[JO_3D_MATRIX_STACK_DEPTH] JO_3D_HOT_DATA(03);
static int                                  __jo_3d_matrix_level JO_3D_HOT_DATA(02) = 0;
/** @brief A matrix of the stack is known as a rotation and a translation: the identity, then only pushed, moved and turned
 *  (a camera: measured once, see jo_3d_matrix_is_rotation()). Anything else written in it: not known, the light measures it
 *  for each object (see jo_3d_prepare_light()) */
static bool                                 __jo_3d_matrix_rotation[JO_3D_MATRIX_STACK_DEPTH] JO_3D_HOT_DATA(02);
# define JO_3D_CURRENT_ROTATION             (__jo_3d_matrix_rotation[__jo_3d_matrix_level])
/** @brief jo_3d_push_matrix() calls refused (the stack is full): their jo_3d_pop_matrix() don't pop */
static int                                  __jo_3d_matrix_overflow = 0;
/* Light direction in view space */
static jo_pos3D_fixed                       __jo_3d_light_direction JO_3D_HOT_DATA(02);

/* Transformed vertices of the current object: screen position and view space depth, and the view space positions of the
   vertices behind the near plane or very far outside of the screen */
static jo_3d_vertex                         __jo_3d_vertices[JO_3D_MAX_VERTICES] JO_3D_HOT_DATA(05);
static jo_3d_view_position                  __jo_3d_view[JO_3D_MAX_VERTICES] JO_WORK_RAM_ENGINE_WORK_SECTION;

#ifdef JO_COMPILE_WITH_3D_FOG_SUPPORT
/** @brief Fog: bits of the fraction of a step of the curve (see jo_3d_fog_factor()) */
# define JO_3D_FOG_FRACTION_BITS            (8)
# define JO_3D_FOG_FRACTION_MASK            ((1 << JO_3D_FOG_FRACTION_BITS) - 1)
# if JO_3D_FOG_FRACTION_BITS != 8
#  error "The fog shifts its fractions by jo_shift_right8() (see jo_3d_fog_factor(), jo_3d_apply_fog())"
# endif
/** @brief Fog: shortest distance between its start and its end (Q16.16, see jo_3d_set_fog()) */
# define JO_3D_FOG_MIN_RANGE                (JO_FIXED_1)
/** @brief Fog: colors of a 16 colors texture (4 bits a pixel, see jo_3d_lut_mean_color()) */
# define JO_3D_FOG_LUT_COLORS               (16)
# define JO_3D_FOG_PIXEL_BITS               (4)
# define JO_3D_FOG_PIXEL_MASK               (JO_3D_FOG_LUT_COLORS - 1)
# define JO_3D_FOG_PIXELS_PER_WORD          (32 / JO_3D_FOG_PIXEL_BITS)
/** @brief Fog: vertices of a polygon and components of a color (see jo_3d_apply_fog()) */
# define JO_3D_FOG_VERTICES                 (4)
# define JO_3D_FOG_COMPONENTS               (3)
/** @brief Fog: the gouraud color that changes nothing (without the bit of the RGB colors) */
# define JO_3D_FOG_NEUTRAL                  (JO_3D_LIGHT_NEUTRAL_LEVEL * (1 + 32 + 32 * 32))

/** @brief Fog of the polygons (see jo_3d_set_fog()): the slave CPU has its copy (see jo_3d_slave_begin()) */
typedef struct
{
    bool                                    enabled;
    bool                                    cull;               // See jo_3d_set_fog_culling()
    unsigned short                          color;              // RGB color of the fog
    jo_fixed                                start;
    jo_fixed                                end;
    unsigned int                            scale;              // (depth - start) x scale >> 32: the step of the curve (Q8)
    unsigned short                          curve[JO_3D_FOG_CURVE_POINTS];
    bool                                    curve_set;          // A curve was chosen (see jo_3d_set_fog_curve())
}                                           jo_3d_fog;
#endif

#ifdef JO_COMPILE_WITH_3D_SMOOTH_LIGHT_SUPPORT
/** @brief Meshes lit at their vertices at most (see jo_3d_set_mesh_smooth_light()) */
# define JO_3D_SMOOTH_LIGHT_MESHES          (16)

/** @brief A mesh lit at its vertices: the normal of each point (the mean of the normals of its lit polygons) */
typedef struct
{
    const jo_3d_polygon_data                *key;
    jo_pos3D_fixed                          *normals;
    unsigned int                            point_count;
}                                           jo_3d_smooth_light;
#endif

/** @brief jo_3d_cpu_context.previous_polygon_z: no polygon drawn before (a key is never negative) */
# define JO_3D_NO_PREVIOUS_KEY              (-1)

/** @brief State of the drawing of the 3D polygons by a CPU: the master CPU (jo_3d_mesh_draw(), etc) or the slave CPU
 *  (jo_3d_slave_mesh_draw()) draw at the same time with their own state (internal usage)
 */
typedef struct
{
    jo_3d_vertex                            *vertices;          // Transformed vertices of the current object
    unsigned int                            max_vertices;
    jo_3d_view_position                     *view;              // View space positions of the vertices with JO_3D_CODE_VIEW
    jo_fixed                                (*matrix)[3];       // Current matrix
    jo_fixed                                previous_polygon_z; // Sort key of the last polygon drawn (JO_3D_SORT_PREVIOUS),
                                                                // JO_3D_NO_PREVIOUS_KEY: none
    jo_fixed                                forced_key;         // See jo_3d_emit_subdivided_polygon(), -1: none
    int                                     *depth_bias;
    unsigned int                            clip_table_first;   // Gouraud tables of the clipped and subdivided polygons: the master
    unsigned int                            clip_table_count;   // CPU takes them from the first of the set of the frame up, the slave
    unsigned int                            clip_table_max;     // CPU from the last down (see jo_3d_clip_table())
    unsigned short                          *polygon_count;     // Statistics
    unsigned short                          *vertice_count;
    unsigned short                          *displayed_polygon_count;
    bool                                    slave;              // The commands go to the slave command table (see jo_3d_slave_end())
    bool                                    mirror;             // A reflected view: the front faces are counterclockwise (see jo_3d_set_mirror())
    unsigned short                          clip_mode;          // Draw mode bits of the window (see jo_3d_window_clip())
    const jo_3d_part                        *parts;             // The points in parts with their own matrices (see
    int                                     part_count;         // __jo_3d_draw_parts()), JO_NULL: the current matrix
    int                                     front_shift;        // See jo_3d_set_front_layer(), -1: the normal sort
    const int                               *guard_band;        // See jo_3d_set_guard_band() (the slave CPU: its copy, the
    const jo_pos3D_fixed                    *light_direction;   // master CPU changes them while the slave CPU draws)
    unsigned int                            texture_words;      // Address and size of a tile of the texture (see jo_3d_emit_tile()),
                                                                // 0: the texture of the polygon
    unsigned int                            pixels;             // Pixels drawn by the VDP1 for the object (see JO_PROFILE_3D_PIXELS)
    unsigned short                          gouraud_offset;     // Added to the gouraud tables of the object: its tinted copy (see jo_3d_set_tint())
    unsigned short                          sliver_color;       // The polygon is drawn as a polygon of this color (see jo_3d_emit_sliver()), 0: none
    int                                     environment;        // The environment map of the object (see jo_3d_set_mesh_environment()), -1: none
    const jo_3d_polygon_attribute           *previous_attribute; // The last polygon of the object sorted with the previous one (see
                                                                // __jo_3d_previous_key()), JO_NULL: none
    const jo_pos3D_fixed                    *points;            // Points of the current object (model space) and their count: the
    unsigned int                            point_count;        // exact view space positions of its vertices (see jo_3d_vertex_view())
    const jo_fixed                          *projection_distance; // See jo_3d_set_fov() and its near clipping distance (the slave
    const jo_fixed                          *near_z;            // CPU: its copy, the master CPU changes them while the slave CPU draws)
#ifdef JO_COMPILE_WITH_3D_FOG_SUPPORT
    const jo_3d_fog                         *fog;               // See jo_3d_set_fog() (the slave CPU: its copy)
    unsigned int                            fog_table_first;    // Gouraud tables of the fog: taken as the ones of the clipped
    unsigned int                            fog_table_count;    // polygons (see jo_3d_frame_table())
#endif
#ifdef JO_COMPILE_WITH_3D_SMOOTH_LIGHT_SUPPORT
    const jo_3d_smooth_light                *smooth;            // The object lit at its vertices (see jo_3d_set_mesh_smooth_light()), JO_NULL: none
    unsigned int                            smooth_table_first; // Its gouraud tables: taken as the ones of the clipped polygons
    unsigned int                            smooth_table_count; // (see jo_3d_frame_table())
#endif
    unsigned int                            cell_block_first;   // The pieces of the tiles of the cells of the frame (see jo_3d_cell_block()):
    unsigned int                            cell_block_count;   // the master CPU from the start of the set up, the slave CPU from its end
                                                                // down (offset in the sets, bytes taken)
    const jo_3d_polygon                     *light_detail_mesh; // The last object with a polygon lit in detail by the point
    unsigned int                            light_detail_generation; // lights drawn by the CPU (its polygons), the grids of the
    const unsigned short                    *light_detail_of;   // light of its polygons (see __jo_3d_light_details) when the
                                                                // lights gave them (__jo_3d_light_detail_generation)
    const jo_color                          *light_detail;      // The grid of the polygon drawn, JO_NULL: none
    bool                                    light_whole;        // The polygon drawn is cut for its light only: sorted as one
                                                                // polygon (see jo_3d_light_detail_level())
    bool                                    light_parts;        // The polygon drawn is cut for its light only (see
                                                                // jo_3d_light_parts_row())
    const jo_3d_polygon_range               *point_ranges;      // The points of the ranges drawn, given by the caller (see
    int                                     point_range_count;  // jo_3d_mesh_draw_points_ranges()), JO_NULL: not known
    bool                                    rotation;           // The matrix of the object drawn is known as a rotation and a
                                                                // translation (see __jo_3d_matrix_rotation), false: not known
#ifdef JO_COMPILE_WITH_DUAL_CPU_SUPPORT
    bool                                    cut;                // The polygons of the object drawn are taken by both CPUs (see
                                                                // __jo_3d_cut_mesh_begin())
#endif
}                                           jo_3d_cpu_context;

/** @brief Levels of tiles of a texture (2 x 2, 4 x 4) */
# define JO_3D_TILE_LEVELS                  (2)
/** @brief Levels of tiles of a texture with its finer tiles (8 x 8, 16 x 16 in one sprite, see jo_3d_set_texture_subdivision_fine()) */
# define JO_3D_TILE_FINE_LEVELS             (4)
/** @brief Commands of the frame over which the polygons are not cut for the perspective any more (see
 *  jo_3d_subdivision_level()): at least this share of the table, more when the last frames left room in it (see
 *  __jo_3d_subdivision_budget_more) */
# define JO_3D_SUBDIVISION_BUDGET_LEAST     (jo_vdp1_command_max() * 3 / 5)
/** @brief Commands the budget of the subdivisions leaves free at the end of a frame (the polygons that come into the view at
 *  the next frame), and the room under which the table is taken as full */
# define JO_3D_SUBDIVISION_ROOM             (JO_DIV_BY_8(jo_vdp1_command_max()))
# define JO_3D_SUBDIVISION_FULL             (16)
/** @brief Commands of the frame over which the polygons that cross the near plane are cut in 2 x 2 parts only instead of
 *  4 x 4: the last 64 commands (a few polygons, the nearest ones: the most seen). Cut in 2 x 2 as soon as the perspective
 *  budget was spent, the ground next to the camera had its texture squeezed by up to half of it (streaks, a road
 *  marking in diagonals), in a racing game with 900 commands per frame */
# define JO_3D_NEAR_SUBDIVISION_BUDGET      (jo_vdp1_command_max() - 64)
/** @brief The polygons cut for the perspective: the ones nearer than a depth (see __jo_3d_subdivision_near), in 1/16 of the
 *  projection distance, and its most. Within __jo_3d_subdivision_budget_more only, the polygons cut were the first ones to come: the
 *  ground next to the camera was cut at a frame and not at the next one (the 2 CPUs draw at once, their share changes at
 *  each frame), its texture trembled. The depth is smaller after a frame whose budget was spent, bigger after
 *  JO_3D_SUBDIVISION_NEAR_CALM frames without, by 1/8: the polygons cut are the nearest ones, the same from a frame to the
 *  next */
# define JO_3D_SUBDIVISION_NEAR_MOST        (16 * 64)
# define JO_3D_SUBDIVISION_NEAR_CALM        (30)
/** @brief The least the depth grows by (a projection distance): from a depth of 0 (a frame full for a while), by 1/8 only,
 *  the polygons near the camera stayed whole for minutes after the table had room again */
# define JO_3D_SUBDIVISION_NEAR_STEP        (16)
/** @brief Size on the screen under which a texture copy of a size is used: 11/16 of the next bigger copy (see jo_3d_mipmap()) */
# define JO_3D_MIPMAP_LIMIT(SIZE)           (JO_MULT_BY_2(SIZE) - JO_DIV_BY_2(SIZE) - JO_DIV_BY_8(SIZE))

/** @brief Tiles of a texture for the subdivision of the polygons near the camera (see jo_3d_set_texture_subdivision()) */
typedef struct
{
    unsigned char                           levels;     // 0: none, 1: 2 x 2 tiles, 2: and 4 x 4 tiles, 4: and the finer tiles
                                                        // (JO_3D_TILE_FINE_LEVELS)
    unsigned char                           error;      // Distortion over which a polygon is drawn in parts (pixels), 0:
                                                        // __jo_3d_cut_half_pixels (see jo_3d_set_texture_subdivision_error())
    unsigned short                          sprite[JO_3D_TILE_LEVELS + 1]; // The 2 x 2 tiles, the 4 x 4 tiles: a sprite per level, its
                                                        // tiles one under the other (a sprite per tile would use too many sprites);
                                                        // the 8 x 8 then the 16 x 16 tiles in one sprite (see jo_3d_tile_level())
    jo_fixed                                depth;      // Only the polygons whose nearest vertex is nearer than this are drawn in
                                                        // parts, 0: all (see jo_3d_set_texture_subdivision_depth())
    unsigned short                          cell;       // The texture repeats every cell units: its polygons drawn as a grid of
                                                        // cells, the whole texture on each one, 0: none (see jo_3d_set_texture_grid())
    unsigned char                           used;       // The last frame its tiles of the cache were drawn (JO_3D_TILES_CACHED)
    unsigned char                           cache;      // Its entry of the cache of the tiles (JO_3D_TILES_CACHED)
}                                           jo_3d_texture_tiles;

/** @brief Flag of jo_3d_texture_tiles.levels: the parts of a polygon cut for the perspective of its texture keep the sort key of the
 *  whole polygon (see jo_3d_set_texture_subdivision_near_only()), but for a big polygon mostly out of the screen */
# define JO_3D_TILES_WHOLE_SORT             (0x80)
/** @brief Flag of jo_3d_texture_tiles.levels: a texture without tiles drawn in bands of its lines when its polygons are spread
 *  in depth (see jo_3d_set_texture_bands()): a band of lines of a texture is a texture too (its lines one after the other in
 *  the VRAM), no copy */
# define JO_3D_TILES_BANDS                  (0x40)
/** @brief Flag of jo_3d_texture_tiles.levels: a copy of the texture turned by 90 degrees (sprite[0], see
 *  jo_3d_set_texture_bands_turned()): the bands along its columns */
# define JO_3D_TILES_TURNED                 (0x20)
/** @brief Flag of jo_3d_texture_tiles.levels: its tiles are in the cache of the tiles (made by the engine when its polygons
 *  needed them, see jo_3d_tile_cache_update()): the entry jo_3d_texture_tiles.cache, sprite[] not used (a turned copy kept) */
# define JO_3D_TILES_CACHED                 (0x10)
/** @brief Flag of jo_3d_texture_tiles.levels: the tiles of the texture can't be made in the cache (its size, its colors) */
# define JO_3D_TILES_NO_CACHE               (0x08)
/** @brief Flag of the band count of a polygon: the bands of the turned copy (see jo_3d_band_count()) */
# define JO_3D_BANDS_TURNED                 (0x40)
/** @brief Flag of the level of a polygon: drawn as a grid (see jo_3d_emit_grid()) */
# define JO_3D_GRID_LEVEL                   (0x100)
/** @brief Most cells on a side of a polygon drawn as a grid (see jo_3d_emit_grid()) */
# define JO_3D_GRID_MAX                     (16)
/** @brief Size of a cell on the screen (pixels) under which a grid has half its cells on a side (far away: the texture
 *  repeated half as often, under the size where it is seen) */
# define JO_3D_GRID_LOD_PIXELS              (4)
/** @brief Bands of a polygon through the near plane (see jo_3d_band_count()) */
# define JO_3D_NEAR_BANDS                   (8)
/** @brief Most bands of a polygon (see jo_3d_band_count()) */
# define JO_3D_BANDS_MAX                    (16)
/** @brief Levels of tiles of a texture (without the flag) */
/** @brief Bits of jo_3d_texture_tiles.levels that count the levels (the others: the flags JO_3D_TILES_xxx) */
# define JO_3D_TILE_LEVEL_MASK              (7)
# define JO_3D_TILE_LEVEL_COUNT(T)          ((T)->levels & JO_3D_TILE_LEVEL_MASK)
/** @brief The last sprite of the tiles of a texture (the finer levels share one) */
# define JO_3D_TILE_LAST_SPRITE(T)          ((T)->sprite[JO_MIN(JO_3D_TILE_LEVEL_COUNT(T), JO_3D_TILE_LEVELS + 1) - 1])

/* The tiles of each texture: a pointer per sprite (JO_NULL: none), the tiles in a pool (see jo_3d_tiles_for_write()). Most
   sprites have none (the smaller copies and the tiles of a texture are sprites too): 4 bytes per sprite instead of 12 (with
   the smaller copies: 51 KB for the 1600 sprites of a 3D game, 27 textures with smaller copies and 38 with tiles) */
/* (read by the assembly polygon loop: kept with their names by the link time optimization) */
jo_3d_texture_tiles                         *__jo_3d_tiles[JO_MAX_SPRITE] __attribute__((used, externally_visible));

/** @brief No tiles (read in place of the tiles of a texture without them) */
/* (read by the assembly polygon loop for a texture never set: kept with its name by the link time optimization) */
const jo_3d_texture_tiles                   __jo_3d_no_tiles __attribute__((used, externally_visible));

/*
** The cache of the tiles: a texture whose polygons are drawn near the camera or spread in depth gets its tiles without a
** call of the game (jo_3d_set_texture_subdivision()). The polygons ask for them (__jo_3d_tile_wanted), the master CPU makes
** them at the end of the frame in the VRAM after the sprites (given back to the sprites when a texture needs it), the
** tiles not drawn for a while are replaced by the next ones. Until they are made, the polygons are drawn as before
*/
/** @brief Textures whose tiles are in the cache at the same time */
# define JO_3D_TILE_CACHE_ENTRIES           (48)
/** @brief Bytes of tiles made at the end of a frame at most (the CPU copies them in the VRAM: about 2 ms for 8 KB) */
# define JO_3D_TILE_CACHE_FRAME_BYTES       (16384)
/** @brief Most VRAM of the cache */
# define JO_3D_TILE_CACHE_MAX_BYTES         (262144)
/** @brief Frames since their last use after which tiles can be replaced (the VDP1 draws a frame while the next one is
 *  made: the tiles of the 2 last frames are still read) */
# define JO_3D_TILE_CACHE_KEEP_FRAMES       (3)
/** @brief Alignment of the tiles in the VRAM (the unit of the addresses of the VDP1: 8 bytes; a line of the cache: 32) */
# define JO_3D_TILE_CACHE_ALIGN             (32)

typedef struct
{
    short                                   texture;    // Texture of the tiles, -1: free
    signed char                             fine;       // The entry of its finer tiles (8 x 8 and 16 x 16, see
                                                        // jo_3d_set_texture_subdivision_fine()), -1: none; JO_3D_TILE_CACHE_FINE:
                                                        // this entry holds the finer tiles of another one
    unsigned char                           cmode;      // Color mode of the texture (JO_VDP1_TEXTURE_SIZE_SHIFT_xxx)
    unsigned int                            adr;        // Offset in the VRAM (bytes)
    unsigned int                            size;       // Bytes
}                                           jo_3d_tile_cache_entry;
/** @brief jo_3d_tile_cache_entry.fine of an entry that holds the finer tiles of another one */
# define JO_3D_TILE_CACHE_FINE              (-2)
/** @brief Values of __jo_3d_tile_wanted: the tiles, the finer tiles (a texture magnified near the camera), never (its size
 *  or its colors: no tiles possible, not asked again until the sprite is freed) */
# define JO_3D_TILE_WANTED                  (1)
# define JO_3D_TILE_WANTED_FINE             (2)
# define JO_3D_TILE_WANTED_NEVER            (0xFF)

static jo_3d_tile_cache_entry               __jo_3d_tile_cache[JO_3D_TILE_CACHE_ENTRIES];
/** @brief The tiles of the textures without settings of the game, each one with its entry of the cache (no jo_malloc() while
 *  the game runs: a block per texture near the camera fragmented the memory) */
static jo_3d_texture_tiles                  __jo_3d_tile_cache_tiles[JO_3D_TILE_CACHE_ENTRIES];
/** @brief The sprites of the tiles of each entry of the cache (the finer tiles: the first one); outside of the sprites of
 *  the engine: their color mode is the one of the entry (see jo_3d_tile_line_bytes()) */
static jo_texture_definition                __jo_3d_tile_cache_level[JO_3D_TILE_CACHE_ENTRIES][JO_3D_TILE_LEVELS];
/** @brief The bottom of the cache in the VRAM (offset, bytes): the cache from there to the end of the sprites, 0: no cache yet */
static unsigned int                         __jo_3d_tile_cache_bottom = 0;
/** @brief The textures whose polygons asked for tiles in this frame (written by both CPUs through their cache-through
 *  addresses) */
static unsigned char                        __jo_3d_tile_wanted[JO_MAX_SPRITE];
static volatile bool                        __jo_3d_tile_any_wanted = false;
/** @brief The frames made (the stamps of use of the tiles of the cache) */
static unsigned char                        __jo_3d_tile_frame = 0;
/** @brief The depth beyond which the polygons are not cut for the perspective (see JO_3D_SUBDIVISION_NEAR_MOST): in 1/16 of
 *  the projection distance, set by the master CPU at the end of each frame (read by both CPUs without the cache) */
static int                                  __jo_3d_subdivision_near = JO_3D_SUBDIVISION_NEAR_MOST;
/** @brief A polygon of the frame was not cut for the perspective because of __jo_3d_subdivision_budget_more (written by both CPUs
 *  without the cache), and the frames in a row without that */
static volatile bool                        __jo_3d_subdivision_refused = false;
/** @brief Commands added to JO_3D_SUBDIVISION_BUDGET_LEAST: the budget of the subdivisions of the frame, set by the master CPU
 *  at the end of each frame (read by both CPUs without the cache). With a fixed share of the table, a frame that held more
 *  commands than it before any cut (many objects) had no polygon cut at all, with room left in the table: the ground next
 *  to the camera was drawn as whole polygons, its texture slid and its straight lines were broken. The budget follows the
 *  room the last frame left: more when polygons were refused with room left, less when the room is under
 *  JO_3D_SUBDIVISION_ROOM, the least when the table was full */
static int                                  __jo_3d_subdivision_budget_more = 0;
static int                                  __jo_3d_subdivision_calm = 0;

/*
** Cells (see jo_3d_emit_cells()): a part of a subdivided polygon that crosses the near plane or goes far outside of the
** screen is cut into cells, each one drawn with exactly its piece of the tile: its lines (the VDP1 starts a texture at any
** line), its columns copied into a block of the VRAM when it is narrower than the tile
*/

/** @brief Bytes of the pieces of the tiles of a frame (a set per frame in turn, as the gouraud tables of the clipped polygons:
 *  the VDP1 draws the previous frame, see JO_3D_CLIP_GOURAUD_SETS) */
# define JO_3D_CELL_SET_BYTES               (4096)
/** @brief Bytes of a piece at most (a bigger one: the cell is cut, its lines first) */
# define JO_3D_CELL_PIECE_BYTES             (512)
/** @brief Bytes of the sets (in the cache of the tiles) */
# define JO_3D_CELL_SCRATCH_BYTES           (JO_3D_CELL_SET_BYTES * JO_3D_CLIP_GOURAUD_SETS)
/** @brief The sets in the VRAM (offset, bytes), 0: none yet (taken in the cache of the tiles at the end of a frame that
 *  needed them, see jo_3d_tile_cache_update()) */
static unsigned int                         __jo_3d_cell_scratch = 0;
/** @brief A cell needed a piece and there were no sets (written by both CPUs through their cache-through addresses) */
static volatile bool                        __jo_3d_cell_scratch_wanted = false;
/** @brief The set of the frame (offset in the sets), and the bytes taken by each CPU in the frame (through the cache) */
static unsigned int                         __jo_3d_cell_block_base = 0;
static volatile unsigned int                __jo_3d_cell_blocks_used[2] = {0, 0};

// (the assembly polygon loop reads the pointer of the tiles at sprite x 4, then their levels, error and depth)
// (the assembly polygon loop uses these values, see its label 50)
_Static_assert((JO_3D_CODE_SCREEN | JO_3D_CODE_VIEW) == 79 &&
               JO_3D_CODE_MASK == 127 && JO_3D_SLIVER_EXTENT == 64 && JO_3D_SLIVER_WIDTH == 4, "__jo_3d_polygon_loop: constants");
_Static_assert(__builtin_offsetof(jo_3d_texture_tiles, depth) == 8, "__jo_3d_polygon_loop: offset of depth");
_Static_assert(__builtin_offsetof(jo_3d_polygon_attribute, draw_mode) == 4 && JO_VDP1_COLOR_CALC_HALF_TRANSPARENT == 3,
               "__jo_3d_polygon_loop: the draw mode of the attribute (half transparent)");
_Static_assert(__builtin_offsetof(jo_3d_texture_tiles, error) == 1, "jo_3d_texture_tiles: the error in the padding after levels");

/** @brief Distortion of a texture allowed (half pixels: 2 x the distortion, see jo_3d_subdivision_level()): more, the polygon is
 *  drawn in 2 x 2 parts (4 x 4 parts above 4 times more). From 4 pixels to 8 when the CPUs have little time left, to 12 when the
 *  frame is late: the points of the cuts move with it (see jo_3d_cut_middle()), the texture never jumps */
# define JO_3D_CUT_LEAST                    (8)
# define JO_3D_CUT_MOST                     (16)
# define JO_3D_CUT_MOST_LATE                (24)
/** @brief The time of the frame (in 1/16) over which the distortion grows, and under which it goes back: up to JO_3D_CUT_MOST, then
 *  up to JO_3D_CUT_MOST_LATE */
# define JO_3D_CUT_BUSY                     (14)
# define JO_3D_CUT_FREE                     (12)
# define JO_3D_CUT_LATE                     (16)
# define JO_3D_CUT_IN_TIME                  (14)
/** @brief Products of 64 bits brought under it before they are divided as fixed points (see jo_3d_cut_middle()) */
# define JO_3D_CUT_WORD                     (JO_INT_TO_FIXED(4096))
/** @brief Ticks of jo_time_get_frc() in a second (32 cycles each, 26.85 MHz: 6 % more in the 352 and 704 pixels modes) */
# define JO_3D_TICKS_PER_SECOND             (838952u)
/** @brief Frames between 2 steps (a half pixel) of the distortion: up, down */
# define JO_3D_CUT_UP_FRAMES                (4)
# define JO_3D_CUT_DOWN_FRAMES              (16)
/** @brief The distortion allowed now for the textures without their own (see jo_3d_set_texture_subdivision_error()): set by the
 *  master CPU between 2 frames, read without the cache (the assembly polygon loop too) */
unsigned char                               __jo_3d_cut_half_pixels __attribute__((used, externally_visible)) = JO_3D_CUT_LEAST;
/** @brief The ticks at the start of the frame, and the frames since the last step of the distortion */
static unsigned short                       __jo_3d_frame_start_ticks = 0;
static int                                  __jo_3d_cut_frames = 0;

/** @brief The distortion allowed for a texture (half pixels) */
static  __jo_force_inline int               jo_3d_cut_limit(const jo_3d_texture_tiles * const tiles)
{
    return (tiles != JO_NULL && tiles->error != 0 ? JO_MULT_BY_2(tiles->error) :
            *(volatile unsigned char *)JO_CACHE_THROUGH(&__jo_3d_cut_half_pixels));
}

/** @brief The rectangle of the screen where the objects can be seen (see jo_3d_set_view_rect()): the slopes of its 4 planes
 *  (left, right, top, bottom: x = k * z) and their margins (sqrt(1 + k * k), about) */
typedef struct
{
    bool                                    enabled;
    bool                                    empty;
    jo_fixed                                k[4];
    jo_fixed                                margin[4];
}                                           jo_3d_view_rect_planes;

static jo_3d_view_rect_planes               __jo_3d_view_rect = {false, false, {0, 0, 0, 0}, {0, 0, 0, 0}};
/** @brief Its copy for the slave CPU (see jo_3d_slave_begin(): the master CPU can change it while the slave CPU draws, for
 *  the rear-view mirror for instance) */
static jo_3d_view_rect_planes               __jo_3d_slave_view_rect = {false, false, {0, 0, 0, 0}, {0, 0, 0, 0}};

/** @brief The side planes of the screen for jo_3d_is_sphere_visible(): their slopes (|x| = kx * z, |y| = ky * z) and margins,
 *  computed again only when the projection distance changes (a copy per CPU: each CPU writes only its own) */
typedef struct
{
    jo_fixed                                projection_distance;    // (0: not computed yet)
    jo_fixed                                kx;
    jo_fixed                                ky;
    jo_fixed                                margin_x;
    jo_fixed                                margin_y;
    int                                     height_2;               // (the height changes alone: 224 to 240 lines)
}                                           jo_3d_screen_planes;

static jo_3d_screen_planes                  __jo_3d_screen_planes = {0, 0, 0, 0, 0, 0};
static jo_3d_screen_planes                  __jo_3d_slave_screen_planes = {0, 0, 0, 0, 0, 0};

void                                        __jo_3d_screen_width_changed(void)
{
    // (no projection distance is 0: computed again at the next test)
    JO_ZERO(__jo_3d_screen_planes.projection_distance);
    JO_ZERO(__jo_3d_slave_screen_planes.projection_distance);
}

/** @brief Smaller copies of a texture (see jo_3d_set_texture_mipmaps()) */
typedef struct
{
    unsigned char                           levels;     // 0: none, 1: half size, 2: half and quarter size
    unsigned short                          first;      // Sprite of the half size (the quarter size is the next sprite)
    unsigned short                          width[2];   // The copy of a level is used up to these sizes on the screen
    unsigned short                          height[2];  // (see __jo_3d_mipmap_select(), computed once)
    int                                     area[2];
}                                           jo_3d_texture_mipmaps;

/* The smaller copies of each texture: a pointer per sprite (JO_NULL: none), as the tiles (4 bytes per sprite instead of 20) */
jo_3d_texture_mipmaps                       *__jo_3d_mipmaps[JO_MAX_SPRITE] __attribute__((used, externally_visible));
// (the assembly polygon loop reads the pointer of the copies at sprite x 4, then their fields at these offsets)
_Static_assert(__builtin_offsetof(jo_3d_texture_mipmaps, first) == 2 && __builtin_offsetof(jo_3d_texture_mipmaps, width) == 4 &&
               __builtin_offsetof(jo_3d_texture_mipmaps, height) == 8 && __builtin_offsetof(jo_3d_texture_mipmaps, area) == 12,
               "__jo_3d_polygon_loop: offsets of jo_3d_texture_mipmaps");

/** @brief Flags of a texture for the assembly polygon loop (see jo_3d_update_texture_flags()): one byte per texture, the
 *  tiles and the smaller copies are read only when the texture has them (the 2 tables of 12 and 20 bytes per texture don't
 *  stay in the 4 KB cache) */
# define JO_3D_TEXTURE_HAS_TILES            (1)
# define JO_3D_TEXTURE_HAS_MIPMAPS          (2)
/** @brief Flag of __jo_3d_texture_flags: its polygons are drawn as a grid (see jo_3d_set_texture_grid()): always by the C code */
# define JO_3D_TEXTURE_GRID                 (4)
/** @brief Flag of __jo_3d_texture_flags: a texture without tiles that never gets them (its size, its colors, see
 *  jo_3d_tile_cache_never()): its polygons are not tested for them. Without tiles and without this flag, its polygons spread
 *  in depth ask for the tiles of the cache */
# define JO_3D_TEXTURE_NO_TILES             (8)
unsigned char                               __jo_3d_texture_flags[JO_MAX_SPRITE] __attribute__((used, externally_visible));
/** @brief JO_VDP1_HIGH_SPEED_SHRINK: added to the draw mode of every textured polygon (see jo_3d_set_high_speed_shrink(),
 *  on by default) */
unsigned int                                __jo_3d_high_speed_shrink __attribute__((used, externally_visible)) = JO_VDP1_HIGH_SPEED_SHRINK;

/** @brief Compute the flags of a texture again (after a change of its tiles or of its smaller copies)
 *  @param sprite_id Texture
 */
/*
** The pools of the tiles and of the smaller copies of the textures: JO_3D_TEXTURE_POOL textures of each, the next ones
** allocated (jo_malloc(): a game with more textures with tiles or copies than that, see JO_3D_TEXTURE_POOL)
*/

/** @brief Textures with tiles, and textures with smaller copies, kept in the pools of the engine (more: allocated) */
#ifndef JO_3D_TEXTURE_POOL
# define JO_3D_TEXTURE_POOL                 (JO_MAX_SPRITE / 16 < 16 ? 16 : JO_MAX_SPRITE / 16)
#endif

static jo_3d_texture_tiles                  __jo_3d_tile_pool[JO_3D_TEXTURE_POOL];
static unsigned char                        __jo_3d_tile_pool_used[JO_3D_TEXTURE_POOL];
static jo_3d_texture_mipmaps                __jo_3d_mipmap_pool[JO_3D_TEXTURE_POOL];
static unsigned char                        __jo_3d_mipmap_pool_used[JO_3D_TEXTURE_POOL];

/** @brief A cleared entry of a pool, else allocated
 *  @return The entry, JO_NULL if out of memory
 */
static void                                 *jo_3d_texture_entry_new(unsigned char * const pool, unsigned char * const used,
                                                                     const unsigned int size)
{
    void                                    *entry;
    int                                     k;

    for (JO_ZERO(k); k < JO_3D_TEXTURE_POOL; ++k)
        if (!used[k])
        {
            used[k] = 1;
            entry = pool + k * size;
            jo_memset(entry, 0, size);
            return (entry);
        }
    if ((entry = jo_malloc(size)) != JO_NULL)
        jo_memset(entry, 0, size);
    return (entry);
}

/** @brief The tiles of a texture are those of an entry of the cache (a texture without settings of the game) */
static  __jo_force_inline bool              jo_3d_tiles_of_cache(const jo_3d_texture_tiles * const tiles)
{
    return (tiles >= __jo_3d_tile_cache_tiles && tiles < __jo_3d_tile_cache_tiles + JO_3D_TILE_CACHE_ENTRIES);
}

/** @brief Give back an entry (to its pool, or to jo_malloc()) */
static void                                 jo_3d_texture_entry_free(void * const entry, unsigned char * const pool,
                                                                     unsigned char * const used, const unsigned int size)
{
    if ((unsigned char *)entry >= pool && (unsigned char *)entry < pool + JO_3D_TEXTURE_POOL * size)
        used[((unsigned char *)entry - pool) / size] = 0;
    else
        jo_free(entry);
}

/** @brief The tiles of a texture, an entry made when it has none (cleared)
 *  @return The tiles, JO_NULL if out of memory
 */
static jo_3d_texture_tiles                  *jo_3d_tiles_for_write(const int sprite_id)
{
    jo_3d_texture_tiles                     *tiles;

    tiles = __jo_3d_tiles[sprite_id];
    if (tiles != JO_NULL && !jo_3d_tiles_of_cache(tiles))
        return (tiles);
    __jo_3d_tiles[sprite_id] = (jo_3d_texture_tiles *)jo_3d_texture_entry_new((unsigned char *)__jo_3d_tile_pool, __jo_3d_tile_pool_used,
                                                                              sizeof(jo_3d_texture_tiles));
    // (the tiles of the cache kept with the settings of the game, in an entry of their own)
    if (tiles != JO_NULL)
    {
        if (__jo_3d_tiles[sprite_id] != JO_NULL)
            *__jo_3d_tiles[sprite_id] = *tiles;
        else
            __jo_3d_tiles[sprite_id] = tiles;
    }
    return (__jo_3d_tiles[sprite_id]);
}

/** @brief The tiles of a texture to read (no tiles: an entry without them) */
static  __jo_force_inline const jo_3d_texture_tiles *jo_3d_tiles_of(const int sprite_id)
{
    return (__jo_3d_tiles[sprite_id] != JO_NULL ? __jo_3d_tiles[sprite_id] : &__jo_3d_no_tiles);
}

/** @brief Give back the tiles of a texture */
JO_LOW_WORK_RAM_CODE
static void                                 jo_3d_tiles_release(const int sprite_id)
{
    if (__jo_3d_tiles[sprite_id] == JO_NULL)
        return;
    // (its entries of the cache freed: the flags of the texture are set by the caller)
    if (__jo_3d_tiles[sprite_id]->levels & JO_3D_TILES_CACHED)
    {
        if (__jo_3d_tile_cache[__jo_3d_tiles[sprite_id]->cache].fine >= 0)
            __jo_3d_tile_cache[(int)__jo_3d_tile_cache[__jo_3d_tiles[sprite_id]->cache].fine].texture = -1;
        __jo_3d_tile_cache[__jo_3d_tiles[sprite_id]->cache].texture = -1;
    }
    if (!jo_3d_tiles_of_cache(__jo_3d_tiles[sprite_id]))
        jo_3d_texture_entry_free(__jo_3d_tiles[sprite_id], (unsigned char *)__jo_3d_tile_pool, __jo_3d_tile_pool_used,
                                 sizeof(jo_3d_texture_tiles));
    __jo_3d_tiles[sprite_id] = JO_NULL;
}

/** @brief The smaller copies of a texture, an entry made when it has none (cleared)
 *  @return The copies, JO_NULL if out of memory
 */
static jo_3d_texture_mipmaps                *jo_3d_mipmaps_for_write(const int sprite_id)
{
    if (__jo_3d_mipmaps[sprite_id] == JO_NULL)
        __jo_3d_mipmaps[sprite_id] = (jo_3d_texture_mipmaps *)jo_3d_texture_entry_new((unsigned char *)__jo_3d_mipmap_pool,
                                                                                      __jo_3d_mipmap_pool_used,
                                                                                      sizeof(jo_3d_texture_mipmaps));
    return (__jo_3d_mipmaps[sprite_id]);
}

/** @brief Give back the smaller copies of a texture */
JO_LOW_WORK_RAM_CODE
static void                                 jo_3d_mipmaps_release(const int sprite_id)
{
    if (__jo_3d_mipmaps[sprite_id] == JO_NULL)
        return;
    jo_3d_texture_entry_free(__jo_3d_mipmaps[sprite_id], (unsigned char *)__jo_3d_mipmap_pool, __jo_3d_mipmap_pool_used,
                             sizeof(jo_3d_texture_mipmaps));
    __jo_3d_mipmaps[sprite_id] = JO_NULL;
}

JO_LOW_WORK_RAM_CODE
static void                                 jo_3d_update_texture_flags(const int sprite_id)
{
    const jo_3d_texture_tiles               *tiles;
    const jo_3d_texture_mipmaps             *mip;

    // (the entries left empty given back: tiles not made, no settings; copies not made)
    tiles = __jo_3d_tiles[sprite_id];
    if (tiles != JO_NULL && tiles->levels == 0 && tiles->error == 0 && tiles->depth == 0 && tiles->cell == 0)
        jo_3d_tiles_release(sprite_id);
    mip = __jo_3d_mipmaps[sprite_id];
    if (mip != JO_NULL && mip->levels == 0)
        jo_3d_mipmaps_release(sprite_id);
    tiles = __jo_3d_tiles[sprite_id];
    __jo_3d_texture_flags[sprite_id] = (unsigned char)((tiles != JO_NULL && ((tiles->levels & ~JO_3D_TILES_NO_CACHE) != 0 || tiles->cell != 0) ?
                                                        JO_3D_TEXTURE_HAS_TILES : 0) |
                                                       (tiles != JO_NULL && tiles->cell != 0 ? JO_3D_TEXTURE_GRID : 0) |
                                                       (__jo_3d_mipmaps[sprite_id] != JO_NULL ? JO_3D_TEXTURE_HAS_MIPMAPS : 0) |
                                                       (*(volatile unsigned char *)JO_CACHE_THROUGH(&__jo_3d_tile_wanted[sprite_id]) ==
                                                        JO_3D_TILE_WANTED_NEVER ? JO_3D_TEXTURE_NO_TILES : 0));
}

/** @brief The end of the sprites in the VRAM (offset, bytes) */
JO_LOW_WORK_RAM_CODE
static unsigned int                         jo_3d_tile_cache_sprites_end(void)
{
    return (JO_VDP1_USER_AREA_END_ADDR - JO_VDP1_VRAM - jo_sprite_free_memory());
}

/** @brief The end of the cache in the VRAM (offset, bytes): the end of the area of the sprites */
static  __jo_force_inline unsigned int      jo_3d_tile_cache_top(void)
{
    return (JO_DIV_BY_32(JO_VDP1_USER_AREA_END_ADDR - JO_VDP1_VRAM) * JO_3D_TILE_CACHE_ALIGN);
}

/** @brief An entry of the cache given back: its texture without its tiles (drawn as before they were made) */
JO_LOW_WORK_RAM_CODE
static void                                 jo_3d_tile_cache_evict(jo_3d_tile_cache_entry * const e)
{
    jo_3d_texture_tiles                     *tiles;

    if (e->texture < 0)
        return;
    tiles = __jo_3d_tiles[e->texture];
    if (e->fine == JO_3D_TILE_CACHE_FINE)
    {
        // (the finer tiles only: the 2 x 2 and 4 x 4 tiles kept)
        if (tiles != JO_NULL && (tiles->levels & JO_3D_TILES_CACHED))
        {
            __jo_3d_tile_cache[tiles->cache].fine = -1;
            tiles->levels = (unsigned char)((tiles->levels & ~JO_3D_TILE_LEVEL_MASK) | JO_3D_TILE_LEVELS);
        }
        e->texture = -1;
        return;
    }
    if (e->fine >= 0)
        __jo_3d_tile_cache[(int)e->fine].texture = -1;
    if (tiles != JO_NULL && (tiles->levels & JO_3D_TILES_CACHED))
    {
        tiles->levels &= (unsigned char)~(JO_3D_TILES_CACHED | JO_3D_TILE_LEVEL_COUNT(tiles));
        // (the tiles of a texture without settings of the game: none again)
        if (jo_3d_tiles_of_cache(tiles))
            __jo_3d_tiles[e->texture] = JO_NULL;
        jo_3d_update_texture_flags(e->texture);
    }
    e->texture = -1;
}

/** @brief The bottom of the cache moved up to its lowest entry (the VRAM below it is free for the sprites) */
JO_LOW_WORK_RAM_CODE
static void                                 jo_3d_tile_cache_shrink(void)
{
    unsigned int                            bottom;
    int                                     k;

    bottom = jo_3d_tile_cache_top();
    for (JO_ZERO(k); k < JO_3D_TILE_CACHE_ENTRIES; ++k)
        if (__jo_3d_tile_cache[k].texture >= 0)
            bottom = JO_MIN(bottom, __jo_3d_tile_cache[k].adr);
    if (__jo_3d_cell_scratch != 0)
        bottom = JO_MIN(bottom, __jo_3d_cell_scratch);
    __jo_3d_tile_cache_bottom = bottom;
}

JO_LOW_WORK_RAM_CODE
void                                        __jo_3d_tile_cache_give_back(const unsigned int end)
{
    int                                     k;

    if (__jo_3d_tile_cache_bottom == 0 || end <= __jo_3d_tile_cache_bottom)
        return;
    for (JO_ZERO(k); k < JO_3D_TILE_CACHE_ENTRIES; ++k)
        if (__jo_3d_tile_cache[k].texture >= 0 && __jo_3d_tile_cache[k].adr < end)
            jo_3d_tile_cache_evict(&__jo_3d_tile_cache[k]);
    // (the blocks of the cells: taken again later, see jo_3d_cell_scratch_take())
    if (__jo_3d_cell_scratch != 0 && __jo_3d_cell_scratch < end)
        JO_ZERO(__jo_3d_cell_scratch);
    jo_3d_tile_cache_shrink();
}

static unsigned int                         jo_3d_tile_cache_never(const int sprite_id);

/** @brief The pixels of a texture were replaced (jo_sprite_replace(), a render to image, a video): its tiles of the cache
 *  show its old pixels. They are given back and not made again: a texture that changes at each frame had its tiles copied
 *  again at each frame (the frame rate of a render to image halved), always one frame late */
JO_LOW_WORK_RAM_CODE
void                                        __jo_3d_tile_cache_forget(const int sprite_id)
{
    if (__jo_3d_tiles[sprite_id] == JO_NULL || !(__jo_3d_tiles[sprite_id]->levels & JO_3D_TILES_CACHED))
        return;
    jo_3d_tile_cache_evict(&__jo_3d_tile_cache[__jo_3d_tiles[sprite_id]->cache]);
    jo_3d_tile_cache_never(sprite_id);
}

/** @brief A place in the cache (a gap between its entries, else below them over the free VRAM)
 *  @return Offset in the VRAM (bytes), 0: none
 */
JO_LOW_WORK_RAM_CODE
static unsigned int                         jo_3d_tile_cache_place(const unsigned int size)
{
    unsigned int                            top;
    unsigned int                            adr;
    unsigned int                            best;
    bool                                    overlap;
    int                                     k;
    int                                     j;

    top = jo_3d_tile_cache_top();
    if (__jo_3d_tile_cache_bottom == 0)
        __jo_3d_tile_cache_bottom = top;
    // (the highest place free between the entries: from the top down, under each entry and under the blocks of the cells)
    JO_ZERO(best);
    for (k = -2; k < JO_3D_TILE_CACHE_ENTRIES; ++k)
    {
        if ((k >= 0 && __jo_3d_tile_cache[k].texture < 0) || (k == -2 && __jo_3d_cell_scratch == 0))
            continue;
        adr = (k == -1 ? top : (k == -2 ? __jo_3d_cell_scratch : __jo_3d_tile_cache[k].adr));
        if (adr < __jo_3d_tile_cache_bottom + size)
            continue;
        adr -= size;
        // (the blocks of the cells: taken as an entry)
        overlap = __jo_3d_cell_scratch != 0 && __jo_3d_cell_scratch < adr + size &&
                  __jo_3d_cell_scratch + JO_3D_CELL_SCRATCH_BYTES > adr;
        for (JO_ZERO(j); j < JO_3D_TILE_CACHE_ENTRIES && !overlap; ++j)
            overlap = __jo_3d_tile_cache[j].texture >= 0 && __jo_3d_tile_cache[j].adr < adr + size &&
                      __jo_3d_tile_cache[j].adr + __jo_3d_tile_cache[j].size > adr;
        if (!overlap && adr > best)
            best = adr;
    }
    if (best != 0)
        return (best);
    // (below the cache, over the VRAM after the sprites)
    if (top - __jo_3d_tile_cache_bottom + size > JO_3D_TILE_CACHE_MAX_BYTES ||
        __jo_3d_tile_cache_bottom < jo_3d_tile_cache_sprites_end() + size)
        return (0);
    __jo_3d_tile_cache_bottom -= size;
    return (__jo_3d_tile_cache_bottom);
}

/** @brief The tiles of a level written in the VRAM: tile (i, j) of n x n under the tile before it (see
 *  jo_3d_make_texture_subdivision())
 *  @param src The texture in the VRAM
 *  @param dst The tiles in the VRAM
 *  @param line Bytes of a line of the texture
 *  @param n Tiles per side
 *  @param th Lines of a tile
 */
JO_LOW_WORK_RAM_CODE
static void                                 jo_3d_tile_cache_copy(const volatile unsigned short * const src, volatile unsigned short *dst,
                                                                  const int line, const int n, const int th)
{
    const volatile unsigned short           *from;
    int                                     words;
    int                                     i;
    int                                     j;
    int                                     y;
    int                                     w;

    words = JO_DIV_BY_2(line) / n;
    for (JO_ZERO(j); j < n; ++j)
        for (JO_ZERO(i); i < n; ++i)
            for (JO_ZERO(y); y < th; ++y)
            {
                from = src + (j * th + y) * JO_DIV_BY_2(line) + i * words;
                for (JO_ZERO(w); w < words; ++w)
                    *dst++ = from[w];
            }
}

/** @brief Tiles per side of a level (no shift by a variable amount: the SH-2 has no barrel shifter) */
static  __jo_force_inline int               jo_3d_tiles_per_side(const int level)
{
    return (level == 0 ? 2 : (level == 1 ? 4 : (level == 2 ? 8 : 16)));
}

/** @brief Bytes of texels: 2 per texel (RGB), 1 per texel (256 colors), 2 texels per byte (16 colors; no shift by a
 *  variable amount: the SH-2 has no barrel shifter) */
static  __jo_force_inline int               jo_3d_texel_bytes(const int texels, const int cmode)
{
    if (cmode == JO_VDP1_TEXTURE_SIZE_SHIFT_16_COLORS)
        return (JO_DIV_BY_2(texels));
    return (cmode == JO_VDP1_TEXTURE_SIZE_SHIFT_256_COLORS ? texels : JO_MULT_BY_2(texels));
}

/** @brief Lines of the sprite of the finer tiles per 8 lines of the texture: 64 tiles of an 8th of its height, then 256 tiles
 *  of a 16th (as high as 128 tiles of an 8th) */
# define JO_3D_FINE_SPRITE_LINES_PER_8      (192)

/** @brief Bytes of a line of the finer tiles at most: 64 texels of 16 bits (see jo_3d_fine_tiles_width()) */
# define JO_3D_FINE_LINE_MAX_BYTES          (128)
/** @brief Bytes of a line of a texture at most: 504 texels of 16 bits (the widest texture of the VDP1) */
# define JO_3D_FINE_SOURCE_MAX_BYTES        (1008)

/** @brief Width of the finer tiles in their sprite: the one of the 8 x 8 tiles, 8 texels at least (16 for 16 colors: a line of
 *  8 bytes, the unit of the addresses of the VDP1, see jo_3d_cell_texture_words()); a narrower tile has each texel repeated (the
 *  VDP1 spreads the width of the tile over the line: the same place on the screen)
 *  @return The width, 0 if the texture cannot have finer tiles
 */
JO_LOW_WORK_RAM_CODE
static int                                  jo_3d_fine_tiles_width(const jo_texture_definition * const texture, const int cmode)
{
    int                                     fw;

    fw = JO_MAX(texture->width / 8, cmode == JO_VDP1_TEXTURE_SIZE_SHIFT_16_COLORS ? 16 : 8);
    if (JO_MOD_POW2(texture->width, 16) != 0 || JO_MOD_POW2(texture->height, 16) != 0 || fw % (texture->width / 8) != 0 ||
        fw % (texture->width / 16) != 0)
        return (0);
    return (fw);
}

/** @brief The lines of the finer tiles: the 8 x 8 tiles then the 16 x 16 tiles, each one under the other (tile (i, j) of a
 *  level from the line first + (j * n + i) * th). Each line of the texture read once per level (from the VRAM: slow to read
 *  texel by texel), then the lines of its tiles written
 *  @param write Called with each line of the tiles (its texels in the mode of the texture), its index and the data given here
 */
JO_LOW_WORK_RAM_CODE
static void                                 jo_3d_fine_tiles_lines(const jo_texture_definition * const texture, const int cmode,
                                                                   const int fw,
                                                                   void (*write)(const unsigned char *, int, int, void *),
                                                                   void * const data)
{
    const unsigned char                     *pixels;
    unsigned short                          source[JO_DIV_BY_2(JO_3D_FINE_SOURCE_MAX_BYTES)];
    unsigned short                          out[JO_DIV_BY_2(JO_3D_FINE_LINE_MAX_BYTES)];
    unsigned char                           *in8;
    unsigned char                           *out8;
    int                                     line;
    int                                     bytes;
    int                                     first;
    int                                     level;
    int                                     n;
    int                                     tw;
    int                                     th;
    int                                     repeat;
    int                                     col;
    int                                     c;
    int                                     i;
    int                                     j;
    int                                     k;
    int                                     x;
    int                                     y;

    pixels = (const unsigned char *)(JO_VDP1_VRAM + JO_MULT_BY_8(texture->adr));
    line = jo_3d_texel_bytes(texture->width, cmode);
    bytes = jo_3d_texel_bytes(fw, cmode);
    in8 = (unsigned char *)source;
    out8 = (unsigned char *)out;
    JO_ZERO(first);
    for (level = 2; level < JO_3D_TILE_FINE_LEVELS; ++level)
    {
        n = jo_3d_tiles_per_side(level);
        tw = texture->width / n;
        th = texture->height / n;
        repeat = fw / tw;
        for (JO_ZERO(j); j < n; ++j)
            for (JO_ZERO(y); y < th; ++y)
            {
                jo_memcpy(source, pixels + (j * th + y) * line, (unsigned int)line);
                for (JO_ZERO(i); i < n; ++i)
                {
                    for (JO_ZERO(x), col = i * tw; col < (i + 1) * tw; ++col)
                        for (JO_ZERO(k); k < repeat; ++k, ++x)
                        {
                            if (cmode == JO_VDP1_TEXTURE_SIZE_SHIFT_16_COLORS)
                            {
                                // (the first texel of a byte in its high 4 bits)
                                c = (col & 1) ? (in8[JO_DIV_BY_2(col)] & 0xF) : JO_DIV_BY_16(in8[JO_DIV_BY_2(col)]);
                                if (x & 1)
                                    out8[JO_DIV_BY_2(x)] |= (unsigned char)c;
                                else
                                    out8[JO_DIV_BY_2(x)] = (unsigned char)JO_MULT_BY_16(c);
                            }
                            else if (cmode == JO_VDP1_TEXTURE_SIZE_SHIFT_256_COLORS)
                                out8[x] = in8[col];
                            else
                                out[x] = source[col];
                        }
                    write(out8, bytes, first + (j * n + i) * th + y, data);
                }
            }
        first += n * n * th;
    }
}

/** @brief A free entry of the cache and its place in the VRAM (the tiles not drawn for the longest time given back, not
 *  those the VDP1 may still read)
 *  @param bytes Bytes (a multiple of JO_3D_TILE_CACHE_ALIGN)
 *  @return The entry (its place in adr, size), JO_NULL if there is no room now
 */
JO_LOW_WORK_RAM_CODE
static jo_3d_tile_cache_entry               *jo_3d_tile_cache_take(const unsigned int bytes)
{
    unsigned int                            adr;
    unsigned char                           oldest;
    unsigned char                           age;
    int                                     victim;
    int                                     k;

    for (;;)
    {
        victim = -1;
        JO_ZERO(oldest);
        for (JO_ZERO(k); k < JO_3D_TILE_CACHE_ENTRIES; ++k)
        {
            if (__jo_3d_tile_cache[k].texture < 0)
                continue;
            age = (unsigned char)(__jo_3d_tile_frame - __jo_3d_tiles[__jo_3d_tile_cache[k].texture]->used);
            // (the finer tiles of a texture before its other tiles)
            if (age >= JO_3D_TILE_CACHE_KEEP_FRAMES &&
                (age > oldest || (age == oldest && __jo_3d_tile_cache[k].fine == JO_3D_TILE_CACHE_FINE)))
            {
                oldest = age;
                victim = k;
            }
        }
        for (JO_ZERO(k); k < JO_3D_TILE_CACHE_ENTRIES && __jo_3d_tile_cache[k].texture >= 0; ++k)
            ;
        if (k < JO_3D_TILE_CACHE_ENTRIES && (adr = jo_3d_tile_cache_place(bytes)) != 0)
            break;
        if (victim < 0)
            return (JO_NULL);
        jo_3d_tile_cache_evict(&__jo_3d_tile_cache[victim]);
        jo_3d_tile_cache_shrink();
    }
    __jo_3d_tile_cache[k].adr = adr;
    __jo_3d_tile_cache[k].size = bytes;
    __jo_3d_tile_cache[k].fine = -1;
    return (&__jo_3d_tile_cache[k]);
}

/** @brief A texture whose tiles can't be made (its size, its colors): not asked again (until the sprite is freed)
 *  @return 0 (no bytes written)
 */
JO_LOW_WORK_RAM_CODE
static unsigned int                         jo_3d_tile_cache_never(const int sprite_id)
{
    if (__jo_3d_tiles[sprite_id] != JO_NULL)
        __jo_3d_tiles[sprite_id]->levels |= JO_3D_TILES_NO_CACHE;
    *(volatile unsigned char *)JO_CACHE_THROUGH(&__jo_3d_tile_wanted[sprite_id]) = JO_3D_TILE_WANTED_NEVER;
    __jo_3d_texture_flags[sprite_id] |= JO_3D_TEXTURE_NO_TILES;
    return (0);
}

/** @brief The tiles of a texture made in the cache (2 x 2 and 4 x 4, like jo_3d_set_texture_subdivision())
 *  @return Bytes written, 0: none (no tiles possible: the texture is marked, or no place now: asked again later)
 */
JO_LOW_WORK_RAM_CODE
static unsigned int                         jo_3d_tile_cache_make(const int sprite_id)
{
    jo_3d_texture_tiles                     *tiles;
    const jo_texture_definition             *texture;
    jo_3d_tile_cache_entry                  *e;
    unsigned int                            line;
    unsigned int                            bytes;
    unsigned int                            adr;
    int                                     cmode;
    int                                     levels;
    int                                     level;
    int                                     n;
    int                                     tw;
    int                                     th;

    tiles = __jo_3d_tiles[sprite_id];
    if (__jo_sprite_def[sprite_id].width == 0 || (tiles != JO_NULL && (JO_3D_TILE_LEVEL_COUNT(tiles) != 0 ||
                                                                       (tiles->levels & JO_3D_TILES_NO_CACHE))))
        return (0);
    texture = &__jo_sprite_def[sprite_id];
    cmode = __jo_sprite_pic[sprite_id].color_mode;
    if (cmode != JO_VDP1_TEXTURE_SIZE_SHIFT_32K_COLORS && cmode != JO_VDP1_TEXTURE_SIZE_SHIFT_256_COLORS &&
        cmode != JO_VDP1_TEXTURE_SIZE_SHIFT_16_COLORS)
        return (jo_3d_tile_cache_never(sprite_id));
    // (the levels whose tiles start at a multiple of 8 bytes: see jo_3d_set_texture_subdivision_4bits())
    line = (unsigned int)jo_3d_texel_bytes(texture->width, cmode);
    JO_ZERO(levels);
    for (level = 0, n = 2; level < JO_3D_TILE_LEVELS; ++level, n *= 2)
    {
        tw = texture->width / n;
        th = texture->height / n;
        if (tw == 0 || th == 0 || JO_MOD_POW2(tw, 8) != 0 || JO_MOD_POW2(jo_3d_texel_bytes(tw * th, cmode), 8) != 0)
            break;
        ++levels;
    }
    bytes = (unsigned int)levels * line * texture->height;
    if (levels == 0 || bytes > JO_DIV_BY_2(JO_3D_TILE_CACHE_MAX_BYTES))
        return (jo_3d_tile_cache_never(sprite_id));
    bytes = (bytes + JO_3D_TILE_CACHE_ALIGN - 1) & ~(JO_3D_TILE_CACHE_ALIGN - 1);
    if ((e = jo_3d_tile_cache_take(bytes)) == JO_NULL)
        return (0);
    e->texture = (short)sprite_id;
    e->cmode = (unsigned char)cmode;
    if (tiles == JO_NULL)
    {
        tiles = &__jo_3d_tile_cache_tiles[e - __jo_3d_tile_cache];
        jo_memset(tiles, 0, sizeof(*tiles));
        __jo_3d_tiles[sprite_id] = tiles;
    }
    adr = e->adr;
    for (level = 0, n = 2; level < levels; ++level, n *= 2)
    {
        tw = texture->width / n;
        th = texture->height / n;
        jo_3d_tile_cache_copy((const volatile unsigned short *)(JO_VDP1_VRAM + JO_MULT_BY_8(texture->adr)),
                              (volatile unsigned short *)(JO_VDP1_VRAM + adr), (int)line, n, th);
        __jo_3d_tile_cache_level[e - __jo_3d_tile_cache][level].width = (unsigned short)tw;
        __jo_3d_tile_cache_level[e - __jo_3d_tile_cache][level].height = (unsigned short)(th * n * n);
        __jo_3d_tile_cache_level[e - __jo_3d_tile_cache][level].adr = (unsigned short)JO_DIV_BY_8(adr);
        __jo_3d_tile_cache_level[e - __jo_3d_tile_cache][level].size = (unsigned short)JO_SPRITE_SIZE_WORD(tw, th * n * n);
        adr += line * texture->height;
    }
    tiles->cache = (unsigned char)(e - __jo_3d_tile_cache);
    tiles->used = __jo_3d_tile_frame;
    tiles->levels = (unsigned char)((tiles->levels & ~JO_3D_TILE_LEVEL_MASK) | JO_3D_TILES_CACHED | levels);
    jo_3d_update_texture_flags(sprite_id);
    return (bytes);
}

/** @brief A line of the finer tiles written in the VRAM (see jo_3d_fine_tiles_lines()): data, the start of the sprite */
JO_LOW_WORK_RAM_CODE
static void                                 jo_3d_fine_line_to_vram(const unsigned char *line, int bytes, int index, void *data)
{
    volatile unsigned short                 *dst;
    const unsigned short                    *src;

    dst = (volatile unsigned short *)data + JO_DIV_BY_2(index * bytes);
    for (src = (const unsigned short *)line; bytes > 0; bytes -= (int)sizeof(unsigned short))
        *dst++ = *src++;
}

/** @brief A line of the finer tiles written in a buffer (see jo_3d_fine_tiles_lines()): data, the start of the buffer */
JO_LOW_WORK_RAM_CODE
static void                                 jo_3d_fine_line_to_buffer(const unsigned char *line, int bytes, int index, void *data)
{
    jo_memcpy((unsigned char *)data + index * bytes, line, (unsigned int)bytes);
}

/** @brief The finer tiles of a texture in the cache (8 x 8 then 16 x 16 in one sprite, see
 *  jo_3d_set_texture_subdivision_fine(): a texture magnified near the camera)
 *  @return Bytes written, 0: none
 */
JO_LOW_WORK_RAM_CODE
static unsigned int                         jo_3d_tile_cache_make_fine(const int sprite_id)
{
    jo_3d_texture_tiles                     *tiles;
    const jo_texture_definition             *texture;
    jo_3d_tile_cache_entry                  *e;
    unsigned int                            bytes;
    int                                     cmode;
    int                                     height;
    int                                     fw;

    tiles = __jo_3d_tiles[sprite_id];
    if (tiles == JO_NULL || !(tiles->levels & JO_3D_TILES_CACHED) || JO_3D_TILE_LEVEL_COUNT(tiles) != JO_3D_TILE_LEVELS ||
        __jo_3d_tile_cache[tiles->cache].fine >= 0)
        return (0);
    texture = &__jo_sprite_def[sprite_id];
    cmode = __jo_sprite_pic[sprite_id].color_mode;
    if ((fw = jo_3d_fine_tiles_width(texture, cmode)) == 0)
        return (0);
    height = JO_3D_FINE_SPRITE_LINES_PER_8 * JO_DIV_BY_8(texture->height);
    bytes = ((unsigned int)jo_3d_texel_bytes(fw, cmode) * (unsigned int)height + JO_3D_TILE_CACHE_ALIGN - 1) &
            ~(JO_3D_TILE_CACHE_ALIGN - 1);
    if (bytes > JO_DIV_BY_2(JO_3D_TILE_CACHE_MAX_BYTES) || (e = jo_3d_tile_cache_take(bytes)) == JO_NULL)
        return (0);
    e->texture = (short)sprite_id;
    e->fine = JO_3D_TILE_CACHE_FINE;
    jo_3d_fine_tiles_lines(texture, cmode, fw, jo_3d_fine_line_to_vram, (void *)(JO_VDP1_VRAM + e->adr));
    e->cmode = (unsigned char)cmode;
    __jo_3d_tile_cache_level[e - __jo_3d_tile_cache][0].width = (unsigned short)fw;
    __jo_3d_tile_cache_level[e - __jo_3d_tile_cache][0].height = (unsigned short)height;
    __jo_3d_tile_cache_level[e - __jo_3d_tile_cache][0].adr = (unsigned short)JO_DIV_BY_8(e->adr);
    __jo_3d_tile_cache_level[e - __jo_3d_tile_cache][0].size = (unsigned short)JO_SPRITE_SIZE_WORD(fw, height);
    __jo_3d_tile_cache[tiles->cache].fine = (signed char)(e - __jo_3d_tile_cache);
    tiles->levels = (unsigned char)((tiles->levels & ~JO_3D_TILE_LEVEL_MASK) | JO_3D_TILE_FINE_LEVELS);
    return (bytes);
}

/** @brief The blocks of the cells taken in the cache of the tiles (see JO_3D_CELL_SCRATCH_BYTES): the tiles not used in the
 *  last frames given back for them if needed */
JO_LOW_WORK_RAM_CODE
static void                                 jo_3d_cell_scratch_take(void)
{
    unsigned int                            adr;
    unsigned char                           oldest;
    unsigned char                           age;
    int                                     victim;
    int                                     k;

    while ((adr = jo_3d_tile_cache_place(JO_3D_CELL_SCRATCH_BYTES)) == 0)
    {
        victim = -1;
        JO_ZERO(oldest);
        for (JO_ZERO(k); k < JO_3D_TILE_CACHE_ENTRIES; ++k)
        {
            if (__jo_3d_tile_cache[k].texture < 0)
                continue;
            age = (unsigned char)(__jo_3d_tile_frame - __jo_3d_tiles[__jo_3d_tile_cache[k].texture]->used);
            if (age >= JO_3D_TILE_CACHE_KEEP_FRAMES && age > oldest)
            {
                oldest = age;
                victim = k;
            }
        }
        if (victim < 0)
            return;
        jo_3d_tile_cache_evict(&__jo_3d_tile_cache[victim]);
        jo_3d_tile_cache_shrink();
    }
    __jo_3d_cell_scratch = adr;
    *(volatile bool *)JO_CACHE_THROUGH(&__jo_3d_cell_scratch_wanted) = false;
}

/** @brief The tiles asked for by the polygons of the frame made in the cache (the master CPU, at the end of the frame) */
JO_LOW_WORK_RAM_CODE
static void                                 jo_3d_tile_cache_update(void)
{
    unsigned int                            made;
    int                                     wanted;
    int                                     k;

    ++__jo_3d_tile_frame;
    if (__jo_3d_cell_scratch == 0 && *(volatile bool *)JO_CACHE_THROUGH(&__jo_3d_cell_scratch_wanted))
        jo_3d_cell_scratch_take();
    if (!*(volatile bool *)JO_CACHE_THROUGH(&__jo_3d_tile_any_wanted))
        return;
    *(volatile bool *)JO_CACHE_THROUGH(&__jo_3d_tile_any_wanted) = false;
    JO_ZERO(made);
    for (JO_ZERO(k); k < JO_MAX_SPRITE; ++k)
    {
        if ((wanted = *(volatile unsigned char *)JO_CACHE_THROUGH(&__jo_3d_tile_wanted[k])) == 0 ||
            wanted == JO_3D_TILE_WANTED_NEVER)
            continue;
        if (made >= JO_3D_TILE_CACHE_FRAME_BYTES)
        {
            *(volatile bool *)JO_CACHE_THROUGH(&__jo_3d_tile_any_wanted) = true;
            break;
        }
        *(volatile unsigned char *)JO_CACHE_THROUGH(&__jo_3d_tile_wanted[k]) = 0;
        made += jo_3d_tile_cache_make(k);
        if (wanted == JO_3D_TILE_WANTED_FINE)
            made += jo_3d_tile_cache_make_fine(k);
    }
}

/** @brief A polygon of a texture would be drawn better with its tiles (or its finer tiles): they are asked for (made at the
 *  end of the frame, see jo_3d_tile_cache_update()) */
static  __jo_force_inline void              jo_3d_want_tiles(const int sprite_id, const unsigned char wanted)
{
    volatile unsigned char                  *slot;

    slot = (volatile unsigned char *)JO_CACHE_THROUGH(&__jo_3d_tile_wanted[sprite_id]);
    if (*slot < wanted)
        *slot = wanted;
    *(volatile bool *)JO_CACHE_THROUGH(&__jo_3d_tile_any_wanted) = true;
}

/*
** Environment maps (see jo_3d_set_mesh_environment()): the polygons of a mesh show a tile of a picture of the surroundings,
** the tile of the direction of their normal in the view (a reflection: it turns with the camera, not with the object)
*/

/** @brief The places added to the table of the environment maps when it is full (see jo_3d_environment_place()) */
# define JO_3D_ENVIRONMENT_MESHES           (8)

/** @brief The widths of the strips of the picture of a mirror (see jo_3d_set_mesh_environment_mirror()): the VDP1 reads a texture from
 *  any of its lines, not from any of its columns. The same widths for all the mirrors (pixels), up to the one of the picture */
# define JO_3D_MIRROR_WIDTHS                (6)
static const unsigned char                  __jo_3d_mirror_widths[JO_3D_MIRROR_WIDTHS] = {8, 16, 24, 32, 48, 64};
/** @brief The columns from a strip to the next one, for each width, and the strips in 8 columns (no division by a variable) */
static const unsigned char                  __jo_3d_mirror_steps[JO_3D_MIRROR_WIDTHS] = {2, 4, 4, 8, 8, 8};
static const unsigned char                  __jo_3d_mirror_strips[JO_3D_MIRROR_WIDTHS] = {4, 2, 2, 1, 1, 1};

typedef struct
{
    const void                              *key;               // The polygons of the mesh, JO_NULL: free
    int                                     sprite;             // The tiles (one under the other)
    int                                     tiles;              // Tiles on a side
    int                                     first_sprite;       // Its first sprite (forgotten when it is freed)
    unsigned int                            tile_step;          // The address of a tile after the previous one (/ 8)
    unsigned int                            tile_size;          // The width / 8 and the height of a tile (low word of the
                                                                // texture words of a command)
    jo_fixed                                (*point_normals)[3]; // Smooth: the normal at each point (object space, the mean of
                                                                // the polygons around it), JO_NULL: a tile per polygon
    unsigned int                            point_count;
    unsigned int                            *point_colors;      // Smooth: the color reflected at each point in the draw in
                                                                // progress (see jo_3d_environment_spread()), 0: not computed yet
                                                                // (after the normals, their block)
    jo_color                                *grid;              // Smooth: the colors of the picture (JO_3D_ENVIRONMENT_GRID
                                                                // cells on a side, the mean of each cell)
    unsigned int                            *grid_texels;       // The texel of the tiles at the center of each cell (live)
    unsigned short                          *live_texels;       // Live: the blocks of 2 x 2 texels of the tiles that show the
    unsigned short                          *live_pixels;       // image of the reflection (the pair of texels at their top, their
    jo_color                                *live_static;       // pixel in the image), the static colors of each block (shown
                                                                // where the image is transparent)
    jo_color                                *live_last;         // The pixel shown by each block (only the blocks that change are
                                                                // written)
    unsigned int                            live_count;
    jo_fixed                                basis[3][3];        // The axes of the reflection at the last draw (view space: right,
                                                                // down, toward the object; master CPU)
    jo_fixed                                distance;           // The distance of the object at the last draw (0: not drawn)
    unsigned int                            *varnish;           // Varnish: the most gouraud of each point (see
                                                                // jo_3d_environment_spread()), then a byte per polygon: varnished
                                                                // (see jo_3d_set_mesh_polygon_varnish()), JO_NULL: none
    unsigned int                            mirror_width;       // Mirror: the size of its picture, 0: not a mirror (see
    unsigned int                            mirror_height;      // jo_3d_set_mesh_environment_mirror())
    unsigned int                            mirror_lut;         // Its color lookup table (/ 8)
    jo_fixed                                mirror_near;        // JO_3D_MIRROR_NEAR / the distance of the object at the last draw
    unsigned int                            mirror_address[JO_3D_MIRROR_WIDTHS]; // The strips of each width: the first one (/ 8)
    unsigned short                          smooth_tables;      // Smooth: the gouraud tables of the polygons (one per polygon in
    unsigned int                            smooth_polygons;    // each of the JO_3D_CLIP_GOURAUD_SETS sets: the frames in progress)
}                                           jo_3d_environment;

/** @brief Cells on a side of the colors of a smooth environment map (see jo_3d_set_mesh_environment_smooth()) */
# define JO_3D_ENVIRONMENT_GRID             (32)
/** @brief The sums of a cell when its mean is computed: red, green, blue, texels */
# define JO_3D_ENVIRONMENT_SUMS             (4)
/** @brief A gouraud value that doesn't change the color (a component of 5 bits) */
# define JO_3D_ENVIRONMENT_NEUTRAL          (16)
# define JO_3D_ENVIRONMENT_COMPONENT        (0x1F)
# define JO_3D_ENVIRONMENT_GREEN_SHIFT      (5)
# define JO_3D_ENVIRONMENT_BLUE_SHIFT       (10)
/** @brief The angle of view of the image of a live reflection (the widest of jo_3d_set_perspective()) */
# define JO_3D_ENVIRONMENT_LIVE_ANGLE       (JO_DEG_TO_ANGLE(160))
/** @brief A block of the live reflection: one pixel of its image for 2 x 2 texels (2 pairs written in 32 bits) */
# define JO_3D_ENVIRONMENT_LIVE_BLOCK       (2)
# define JO_3D_ENVIRONMENT_LIVE_TEXELS      (JO_3D_ENVIRONMENT_LIVE_BLOCK * JO_3D_ENVIRONMENT_LIVE_BLOCK)
# define JO_3D_ENVIRONMENT_PAIR_SHIFT       (16)
/** @brief The 3 components of a color in fields of 10 bits: 4 colors are added, or subtracted from a bias, at once */
# define JO_3D_ENVIRONMENT_FIELD_BITS       (10)
# define JO_3D_ENVIRONMENT_FIELDS(X)        ((unsigned int)(X) | ((unsigned int)(X) << JO_3D_ENVIRONMENT_FIELD_BITS) | ((unsigned int)(X) << (2 * JO_3D_ENVIRONMENT_FIELD_BITS)))
/** @brief The places in the picture of a mirror (see jo_3d_mirror_place()): bits after the point, their fields, the shift from a 16.16
 *  number of pixels x 2, and a mean of 2 places (a bit more) from and to pixels */
# define JO_3D_MIRROR_FRACTION              (5)
# define JO_3D_MIRROR_PLACE_SHIFT           (17 - JO_3D_MIRROR_FRACTION)
# define JO_3D_MIRROR_COLUMN(PLACE)         (((PLACE) >> 16) & 0x7FFF)
# define JO_3D_MIRROR_LINE(PLACE)           ((PLACE) & 0xFFFF)
# define JO_3D_MIRROR_EDGE(PIXELS)          ((PIXELS) << (JO_3D_MIRROR_FRACTION + 1))
# define JO_3D_MIRROR_PIXEL(EDGE)           ((int)((unsigned int)(EDGE) >> (JO_3D_MIRROR_FRACTION + 1)))
/** @brief A position divided by 256, x jo_3d_environment.mirror_near (128 / the distance of the object): half of its direction */
# define JO_3D_MIRROR_SHRINK(X)             (jo_shift_right8(X))
# define JO_3D_MIRROR_NEAR                  (128)
# define JO_3D_MIRROR_LEAST_LINES           (2)
# define JO_3D_MIRROR_MOST_LINES            (254)
# define JO_3D_MIRROR_SPRITE_WIDTH          (8)
/** @brief The blocks of memory of the live mode, first in jo_3d_environment_release() */
# define JO_3D_ENVIRONMENT_LIVE_BLOCKS      (4)
/** @brief Cells of the hash table of the points welded for the smooth normals (per point) */
# define JO_3D_ENVIRONMENT_HASH_FACTOR      (2)

static jo_3d_environment                    *__jo_3d_environments = JO_NULL;
static int                                  __jo_3d_environment_places = 0;
/** @brief The number of environment maps (0: jo_3d_environment_of() does not search, it is called for each object) */
static int                                  __jo_3d_environment_count = 0;

/** @brief Count the environment maps again (after one is added or freed) */
static void                                 jo_3d_count_environments(void)
{
    int                                     k;

    __jo_vdp1_view_changed = true;
    JO_ZERO(__jo_3d_environment_count);
    for (JO_ZERO(k); k < __jo_3d_environment_places; ++k)
        if (__jo_3d_environments[k].key != JO_NULL)
            ++__jo_3d_environment_count;
}

/** @brief Search the environment map of a mesh, -1: none (apart from the code run for each object: see jo_3d_environment_of()) */
static __attribute__((noinline)) int        jo_3d_environment_find(const jo_3d_polygon_data * const pdata)
{
    int                                     k;

    for (JO_ZERO(k); k < __jo_3d_environment_places; ++k)
        if (__jo_3d_environments[k].key == pdata)
            return (k);
    return (-1);
}

/** @brief The environment map of a mesh, -1: none */
static  __jo_force_inline int               jo_3d_environment_of(const jo_3d_polygon_data * const pdata)
{
    return (__jo_3d_environment_count == 0 ? -1 : jo_3d_environment_find(pdata));
}

/** @brief Is the sprite of an environment map its own, and the last one: it can be given back (a mirror shared: not while another mesh
 *  shows it, see jo_3d_share_mesh_environment_mirror()) */
static bool                                 jo_3d_environment_gives_back(const int index)
{
    const int                               sprite = __jo_3d_environments[index].first_sprite;
    int                                     k;

    if (sprite <= 0 || sprite != jo_get_last_sprite_id())
        return (false);
    for (JO_ZERO(k); k < __jo_3d_environment_places; ++k)
        if (k != index && __jo_3d_environments[k].key != JO_NULL && __jo_3d_environments[k].first_sprite == sprite)
            return (false);
    return (true);
}

/** @brief Give back the gouraud tables of a smooth environment map (see jo_3d_set_mesh_environment_smooth()) */
static void                                 jo_3d_environment_free_tables(jo_3d_environment * const e)
{
    if (e->smooth_tables != 0)
        jo_3d_free_gouraud_tables(e->smooth_tables, e->smooth_polygons * JO_3D_CLIP_GOURAUD_SETS);
    JO_ZERO(e->smooth_tables);
    JO_ZERO(e->smooth_polygons);
}

/** @brief Free the memory of the smooth and live modes of an environment map (see jo_3d_set_mesh_environment_smooth(),
 *  jo_3d_set_mesh_environment_live())
 *  @param live_only true: the memory of the live mode only
 */
static void                                 jo_3d_environment_release(jo_3d_environment * const e, const bool live_only)
{
    void                                    **blocks[] = {(void **)&e->live_texels, (void **)&e->live_pixels, (void **)&e->live_static,
                                                          (void **)&e->live_last, (void **)&e->point_normals, (void **)&e->varnish, (void **)&e->grid,
                                                          (void **)&e->grid_texels};
    int                                     i;

    for (JO_ZERO(i); i < (live_only ? JO_3D_ENVIRONMENT_LIVE_BLOCKS : JO_COUNT_OF(blocks)); ++i)
        if (*blocks[i] != JO_NULL)
        {
            jo_free(*blocks[i]);
            *blocks[i] = JO_NULL;
        }
    JO_ZERO(e->live_count);
    if (live_only)
        return;
    jo_3d_environment_free_tables(e);
    JO_ZERO(e->distance);
    JO_ZERO(e->mirror_width);
}


/*
** Tint (see jo_3d_set_tint()): the objects drawn with a tint use a copy of their gouraud tables with the tint added. Each
** mesh keeps JO_3D_TINT_VARIANTS copies (the tints used last): a copy is written again only when a new tint is needed
*/

# define JO_3D_TINT_MESHES                  (16)
# define JO_3D_TINT_VARIANTS                (4)

typedef struct
{
    const void                              *key;               // The polygons of the mesh (jo_3d_polygon_data), JO_NULL: free
    unsigned short                          first;              // Its gouraud tables: first, count
    unsigned short                          count;
    jo_color                                *colors;            // Their colors (work RAM)
    int                                     first_sprite;       // The sprite of the first copy (forgotten when it is freed)
    unsigned short                          table[JO_3D_TINT_VARIANTS];    // The copies
    int                                     tint[JO_3D_TINT_VARIANTS];     // Their tints (packed, -1: none yet)
    unsigned int                            used[JO_3D_TINT_VARIANTS];     // Last use (LRU)
}                                           jo_3d_tint_cache;

static jo_3d_tint_cache                     __jo_3d_tints[JO_3D_TINT_MESHES];
static int                                  __jo_3d_tint = 0;
static int                                  __jo_3d_slave_tint = 0;
static unsigned int                         __jo_3d_tint_clock = 0;
/** @brief The frame of the tints (see jo_3d_tint_offset()): a copy used in this frame is not written again in it (the
 *  slave CPU draws with the copies the master CPU prepared, see jo_3d_slave_set_tint()) */
static unsigned int                         __jo_3d_tint_frame_first_clock = 0;
/** @brief Difference of tint (gouraud units, each component) under which a copy is used for another tint (the characters of
 *  a room have nearly the same tint: fewer copies written) */
# define JO_3D_TINT_NEAR                    (3)

/** @brief A tint packed (see jo_3d_set_tint()) */
static  __jo_force_inline int               jo_3d_pack_tint(const int r, const int g, const int b)
{
    // (steps of 2 gouraud units: fewer copies)
    return (((JO_MIN(JO_MAX(r, -31), 31) >> 1) & 0x1f) | (((JO_MIN(JO_MAX(g, -31), 31) >> 1) & 0x1f) << 5) |
            (((JO_MIN(JO_MAX(b, -31), 31) >> 1) & 0x1f) << 10));
}

void                                        jo_3d_set_tint(const int r, const int g, const int b)
{
    __jo_3d_tint = jo_3d_pack_tint(r, g, b);
    __jo_vdp1_view_changed = true;
}

unsigned short                              jo_3d_get_tint(void)
{
    return ((unsigned short)__jo_3d_tint);
}

void                                        jo_3d_set_packed_tint(const unsigned short tint)
{
    __jo_3d_tint = tint;
    __jo_vdp1_view_changed = true;
}

void                                        jo_3d_slave_set_tint(const unsigned short tint)
{
    __jo_3d_slave_tint = tint;
}

static void                                 __jo_3d_tint_new_frame(void)
{
    __jo_3d_tint_frame_first_clock = __jo_3d_tint_clock + 1;
}

/** @brief A component of a packed tint (signed, gouraud units) */
static  __jo_force_inline int               jo_3d_tint_component(const int tint, const int shift)
{
    int                                     v;

    // (a logical shift, the same 5 bits: the arithmetic shift by 10 was a call of libgcc, ___ashiftrt_r4_10)
    v = (int)(((unsigned int)tint >> shift) & 0x1f);
    return ((v >= 16 ? v - 32 : v) * 2);
}

/** @brief Write a tinted copy of the gouraud tables of a mesh
 *  @remarks Not inlined: its tables on the stack only while a copy is written (not in the frame of jo_3d_draw_polygons(), the
 *           short stack of the slave CPU)
 */
static __attribute__((noinline)) bool       jo_3d_write_tint(const jo_3d_tint_cache * const c, const int variant, const int tint)
{
    jo_color                                *colors;
    const jo_color                          *in;
    const jo_color                          *end;
    jo_color                                *out;
    unsigned short                          red[32];
    unsigned short                          green[32];
    unsigned short                          blue[32];
    unsigned int                            color;
    int                                     k;
    int                                     tr;
    int                                     tg;
    int                                     tb;

    colors = (jo_color *)jo_malloc(c->count * 4 * sizeof(jo_color));
    if (colors == JO_NULL)
        return (false);
    tr = jo_3d_tint_component(tint, 0);
    tg = jo_3d_tint_component(tint, 5);
    tb = jo_3d_tint_component(tint, 10);
    // Each component tinted and clamped once (32 values): a color is 3 reads of these tables (the tables of a character: about
    // 600 colors, written again at each new tint of a character hit)
    for (JO_ZERO(k); k < 32; ++k)
    {
        red[k] = (unsigned short)(JO_MIN(JO_MAX(k + tr, 0), 31) | 0x8000);
        green[k] = (unsigned short)(JO_MIN(JO_MAX(k + tg, 0), 31) << 5);
        blue[k] = (unsigned short)(JO_MIN(JO_MAX(k + tb, 0), 31) << 10);
    }
    for (in = c->colors, end = in + c->count * 4, out = colors; in < end; ++in, ++out)
    {
        color = *in;
        *out = (jo_color)(red[color & 0x1f] | green[(color >> 5) & 0x1f] | blue[(color >> 10) & 0x1f]);
    }
    jo_dma_copy(colors, (void *)(JO_VDP1_VRAM + JO_MULT_BY_8(c->table[variant])), c->count * 4 * sizeof(jo_color));
    jo_free(colors);
    return (true);
}

/** @brief Difference of 2 packed tints: the biggest of their components (gouraud units) */
static  __jo_force_inline int               jo_3d_tint_distance(const int a, const int b)
{
    int                                     d;
    int                                     e;

    d = JO_ABS(jo_3d_tint_component(a, 0) - jo_3d_tint_component(b, 0));
    e = JO_ABS(jo_3d_tint_component(a, 5) - jo_3d_tint_component(b, 5));
    d = JO_MAX(d, e);
    e = JO_ABS(jo_3d_tint_component(a, 10) - jo_3d_tint_component(b, 10));
    return (JO_MAX(d, e));
}

/** @brief The copy of the tables of a mesh nearest to a tint (see jo_3d_tint_offset())
 *  @return The copy, -1: none near enough (JO_3D_TINT_NEAR)
 */
static  __jo_force_inline int               jo_3d_tint_nearest(const jo_3d_tint_cache * const c, const int tint)
{
    int                                     v;
    int                                     best;
    int                                     distance;
    int                                     d;

    best = -1;
    distance = JO_3D_TINT_NEAR + 1;
    for (JO_ZERO(v); v < JO_3D_TINT_VARIANTS; ++v)
    {
        if (c->tint[v] < 0)
            continue;
        d = jo_3d_tint_distance(c->tint[v], tint);
        if (d < distance)
        {
            distance = d;
            best = v;
        }
    }
    return (best);
}

/** @brief The offset to the tinted copy of the gouraud tables of a mesh for the tint of the slave CPU (0: no tint, or no
 *  copy): the copies prepared by the master CPU (see jo_3d_slave_set_tint()), read only, the nearest one */
static __attribute__((noinline)) unsigned short jo_3d_slave_tint_find(const jo_3d_polygon_data * const pdata)
{
    const jo_3d_tint_cache                  *c;
    int                                     k;
    int                                     v;

    for (k = 0, c = __jo_3d_tints; k < JO_3D_TINT_MESHES; ++k, ++c)
        if (c->key == pdata)
        {
            v = jo_3d_tint_nearest(c, __jo_3d_slave_tint);
            return (v < 0 ? 0 : (unsigned short)(c->table[v] - c->first));
        }
    return (0);
}

/** @brief The offset to the tinted copy of the gouraud tables of a mesh for the tint of the slave CPU, 0 without a tint (the
 *  search apart from the code run for each object: jo_3d_slave_tint_find()) */
static  __jo_force_inline unsigned short    jo_3d_slave_tint_offset(const jo_3d_polygon_data * const pdata)
{
    return (__jo_3d_slave_tint == 0 ? 0 : jo_3d_slave_tint_find(pdata));
}

/** @brief The offset to the tinted copy of the gouraud tables of a mesh for the current tint (0: no tint, or no copy)
 *  @remarks A copy used in this frame (see __jo_3d_tint_new_frame()) is not written again: the slave CPU draws with it
 *  (jo_3d_slave_tint_offset()). The copies written in this frame are all used: the nearest one (JO_3D_TINT_NEAR), or none
 */
static unsigned short                       jo_3d_tint_offset(const jo_3d_polygon_data * const pdata)
{
    jo_3d_tint_cache                        *c;
    jo_3d_tint_cache                        *free_cache;
    int                                     first;
    int                                     last;
    int                                     k;
    int                                     v;
    int                                     oldest;

    if (__jo_3d_tint == 0)
        return (0);
    free_cache = JO_NULL;
    for (k = 0, c = __jo_3d_tints; k < JO_3D_TINT_MESHES; ++k, ++c)
    {
        if (c->key == pdata)
            break;
        if (c->key == JO_NULL && free_cache == JO_NULL)
            free_cache = c;
    }
    if (k == JO_3D_TINT_MESHES)
    {
        // A new mesh: its tables (one block), their colors, its copies
        if ((c = free_cache) == JO_NULL)
            return (0);
        first = 0xffff;
        last = -1;
        for (JO_ZERO(k); k < (int)pdata->polygon_count; ++k)
        {
            if (!(pdata->attributes[k].draw_mode & JO_VDP1_COLOR_CALC_GOURAUD) || pdata->attributes[k].gouraud_table == 0)
                continue;
            first = JO_MIN(first, (int)pdata->attributes[k].gouraud_table);
            last = JO_MAX(last, (int)pdata->attributes[k].gouraud_table);
        }
        if (last < first || last - first + 1 > 1024)
            return (0);
        // (no sprite left: the mesh is drawn without its tint, the game goes on)
        if (jo_get_last_sprite_id() + 2 > JO_MAX_SPRITE)
            return (0);
        jo_memset(c, 0, sizeof(*c));
        c->first = (unsigned short)first;
        c->count = (unsigned short)(last - first + 1);
        c->colors = (jo_color *)jo_malloc(c->count * 4 * sizeof(jo_color));
        if (c->colors == JO_NULL)
            return (0);
        jo_memcpy(c->colors, (const void *)(JO_VDP1_VRAM + JO_MULT_BY_8(first)), c->count * 4 * sizeof(jo_color));
        c->first_sprite = jo_get_last_sprite_id() + 1;
        // (the copies in one block of the VRAM: one sprite for the mesh, not one per copy; each new mesh tinted (a character hit,
        // its dead model) took 4 sprites in the middle of the game, the sprites of the level
        // were used up. A block of tables is never drawn: its height over 255 lines doesn't matter. Each copy is
        // an even count of tables: 2 tables per line of 8 pixels)
        {
            unsigned short                  base;
            unsigned short                  stride;

            stride = (unsigned short)((c->count + 1) & ~1);
            base = jo_3d_add_gouraud_tables(JO_NULL, (unsigned int)stride * JO_3D_TINT_VARIANTS);
            if (base == 0)
            {
                jo_free(c->colors);
                c->colors = JO_NULL;
                return (0);
            }
            for (JO_ZERO(v); v < JO_3D_TINT_VARIANTS; ++v)
            {
                c->table[v] = (unsigned short)(base + v * stride);
                c->tint[v] = -1;
            }
        }
        c->key = pdata;
    }
    ++__jo_3d_tint_clock;
    oldest = -1;
    for (JO_ZERO(v); v < JO_3D_TINT_VARIANTS; ++v)
    {
        if (c->tint[v] == __jo_3d_tint)
        {
            c->used[v] = __jo_3d_tint_clock;
            return ((unsigned short)(c->table[v] - c->first));
        }
        // (a copy used in this frame is kept)
        if (c->tint[v] >= 0 && c->used[v] >= __jo_3d_tint_frame_first_clock)
            continue;
        if (oldest < 0 || c->used[v] < c->used[oldest])
            oldest = v;
    }
    if (oldest < 0)
    {
        // (all the copies are used in this frame: the nearest one)
        v = jo_3d_tint_nearest(c, __jo_3d_tint);
        if (v < 0)
            return (0);
        c->used[v] = __jo_3d_tint_clock;
        return ((unsigned short)(c->table[v] - c->first));
    }
    // A new tint: the copy used the longest time ago
    // (out of memory: the copy is not written, not marked as this tint)
    if (!jo_3d_write_tint(c, oldest, __jo_3d_tint))
        return (0);
    c->tint[oldest] = __jo_3d_tint;
    c->used[oldest] = __jo_3d_tint_clock;
    return ((unsigned short)(c->table[oldest] - c->first));
}

void                                        jo_3d_prepare_tint(const jo_3d_mesh * const mesh)
{
    if (mesh != JO_NULL)
        jo_3d_tint_offset(&mesh->data);
}

/** @brief The sprites that fade with the distance, at most (see jo_3d_set_sprite_fade()) */
# define JO_3D_FADE_SPRITES                 (16)

typedef struct
{
    short                                   sprite;     // Sprite (its smaller copies too)
    unsigned short                          bank;       // Color code of its color 0 (multiple of 16)
}                                           jo_3d_fade_sprite;

static jo_3d_fade_sprite                    __jo_3d_fade_sprites[JO_3D_FADE_SPRITES];
static int                                  __jo_3d_fade_sprite_count = 0;

void                                        (*__jo_3d_glow_sprites_freed)(const int sprite_id) = JO_NULL;
void                                        (*__jo_3d_transparency_sprites_freed)(const int sprite_id) = JO_NULL;
void                                        (*__jo_3d_water_sprites_freed)(const int sprite_id) = JO_NULL;

JO_LOW_WORK_RAM_CODE
void                                        __jo_3d_forget_sprites_from(const int sprite_id)
{
    int                                     i;

    // (the tiles and the smaller copies are sprites added after their texture: a texture kept whose copies are freed loses
    // them too; a texture freed loses its tiles, its settings of the tiles and its copies)
    for (JO_ZERO(i); i < JO_MAX_SPRITE; ++i)
    {
        if (__jo_3d_tiles[i] == JO_NULL && __jo_3d_mipmaps[i] == JO_NULL)
            continue;
        if (i >= sprite_id)
        {
            jo_3d_tiles_release(i);
            jo_3d_mipmaps_release(i);
        }
        else
        {
            // (the sprites of the last level are the last ones: one of them freed, the tiles are lost)
            if (__jo_3d_tiles[i] != JO_NULL && JO_3D_TILE_LEVEL_COUNT(__jo_3d_tiles[i]) != 0 &&
                !(__jo_3d_tiles[i]->levels & JO_3D_TILES_CACHED) && (int)JO_3D_TILE_LAST_SPRITE(__jo_3d_tiles[i]) >= sprite_id)
                jo_3d_tiles_release(i);
            // (the turned copy freed: the bands of the texture only)
            else if (__jo_3d_tiles[i] != JO_NULL && (__jo_3d_tiles[i]->levels & JO_3D_TILES_TURNED) &&
                     (JO_3D_TILE_LEVEL_COUNT(__jo_3d_tiles[i]) == 0 || (__jo_3d_tiles[i]->levels & JO_3D_TILES_CACHED)) &&
                     (int)__jo_3d_tiles[i]->sprite[0] >= sprite_id)
                __jo_3d_tiles[i]->levels &= (unsigned char)~JO_3D_TILES_TURNED;
            if (__jo_3d_mipmaps[i] != JO_NULL && (int)__jo_3d_mipmaps[i]->first + __jo_3d_mipmaps[i]->levels - 1 >= sprite_id)
                jo_3d_mipmaps_release(i);
        }
        jo_3d_update_texture_flags(i);
    }
    // (the textures freed: their tiles asked for again when their sprites are reused)
    for (i = JO_MAX(sprite_id, 0); i < JO_MAX_SPRITE; ++i)
    {
        *(volatile unsigned char *)JO_CACHE_THROUGH(&__jo_3d_tile_wanted[i]) = 0;
        __jo_3d_texture_flags[i] &= (unsigned char)~JO_3D_TEXTURE_NO_TILES;
    }
    // The sprites that fade (see jo_3d_set_sprite_fade())
    for (i = __jo_3d_fade_sprite_count - 1; i >= 0; --i)
        if (__jo_3d_fade_sprites[i].sprite >= sprite_id)
            __jo_3d_fade_sprites[i] = __jo_3d_fade_sprites[--__jo_3d_fade_sprite_count];
    // The environment maps
    for (JO_ZERO(i); i < __jo_3d_environment_places; ++i)
        if (__jo_3d_environments[i].key != JO_NULL && __jo_3d_environments[i].first_sprite >= sprite_id)
        {
            jo_3d_environment_release(&__jo_3d_environments[i], false);
            __jo_3d_environments[i].key = JO_NULL;
        }
    jo_3d_count_environments();
    // The tinted copies (and the meshes: their tables are sprites added before them)
    for (JO_ZERO(i); i < JO_3D_TINT_MESHES; ++i)
        if (__jo_3d_tints[i].key != JO_NULL && __jo_3d_tints[i].first_sprite >= sprite_id)
        {
            if (__jo_3d_tints[i].colors != JO_NULL)
                jo_free(__jo_3d_tints[i].colors);
            jo_memset(&__jo_3d_tints[i], 0, sizeof(__jo_3d_tints[i]));
        }
    if (__jo_3d_glow_sprites_freed != JO_NULL)
        __jo_3d_glow_sprites_freed(sprite_id);
    if (__jo_3d_transparency_sprites_freed != JO_NULL)
        __jo_3d_transparency_sprites_freed(sprite_id);
    if (__jo_3d_water_sprites_freed != JO_NULL)
        __jo_3d_water_sprites_freed(sprite_id);
}

void                                        __jo_3d_forget_tint(const jo_3d_polygon_data * const pdata)
{
    int                                     i;
    int                                     sprite;

    // (the copies are given back when they are the last sprite: else they stay in the VRAM, a new mesh in the cache gets
    // new copies)
    for (JO_ZERO(i); i < JO_3D_TINT_MESHES; ++i)
        if (__jo_3d_tints[i].key == pdata)
        {
            sprite = __jo_3d_tints[i].first_sprite;
            if (__jo_3d_tints[i].colors != JO_NULL)
                jo_free(__jo_3d_tints[i].colors);
            jo_memset(&__jo_3d_tints[i], 0, sizeof(__jo_3d_tints[i]));
            if (sprite > 0 && sprite == jo_get_last_sprite_id())
                jo_sprite_free_from(sprite);
        }
}

void                                        __jo_3d_forget_environment(const jo_3d_polygon_data * const pdata)
{
    int                                     k;
    int                                     sprite;
    bool                                    last;

    k = jo_3d_environment_of(pdata);
    if (k < 0)
        return;
    sprite = __jo_3d_environments[k].first_sprite;
    last = jo_3d_environment_gives_back(k);
    jo_3d_environment_release(&__jo_3d_environments[k], false);
    __jo_3d_environments[k].key = JO_NULL;
    jo_3d_count_environments();
    // (its tiles given back when they are the last sprite)
    if (last)
        jo_sprite_free_from(sprite);
}

/* Gouraud tables of the clipped polygons: first table of the set of the frame (see JO_3D_CLIP_GOURAUD_SETS) */
static unsigned int                         __jo_3d_clip_table_base = 0;

/* Clipping: the polygons are clipped when they go further than this distance outside of the screen (see jo_3d_set_guard_band()) */
int                                         __jo_3d_guard_band = JO_3D_DEFAULT_GUARD_BAND;
/** @brief See jo_3d_set_fewer_parts() (read by both CPUs: through the cache-through address) */
static volatile bool                        __jo_3d_fewer_parts = false;
/** @brief The polygons are drawn whole, never in parts (the small picture of a live environment map, see
 *  jo_3d_draw_environment_reflection(): the objects next to its camera were cut in hundreds of cells, more commands than a
 *  frame holds) */
static volatile bool                        __jo_3d_whole_polygons = false;
#ifdef JO_TEST_SPAN
/* Test (JO_TEST_SPAN, read by the game): the vertices transformed by the master CPU, its polygons, the points of their meshes */
unsigned int                                __jo_3d_test_span[3];
#endif

/* Statistics of the current frame */
unsigned short                              __jo_3d_polygon_count = 0;
unsigned short                              __jo_3d_last_frame_polygon_count = 0;
unsigned short                              __jo_3d_vertice_count = 0;
unsigned short                              __jo_3d_displayed_polygon_count = 0;

/* Gouraud tables of the clipped polygons used in the frame by the master CPU and by the slave CPU: they share the set of the
** frame (see jo_3d_clip_table()), read through the cache by the other CPU */
static volatile unsigned int                __jo_3d_clip_tables_used[2] = {0, 0};
/** @brief The gouraud tables of the slave CPU taken for this frame (by its first job: a frame can have several jobs of
 *  the slave CPU, the views of a split screen, whose tables are all drawn with the frame) */
static bool                                 __jo_3d_slave_tables_taken = false;
/** @brief A copy of the commands of the slave CPU was started this frame (by its DMA controller, see jo_3d_slave_end()) */
static bool                                 __jo_3d_slave_copy_started = false;

/** @brief 2^(32 - k) for k from 1 to 31 (k = 0: unused), see jo_3d_set_front_layer() */
static const unsigned int                   __jo_3d_pow2_32[32] =
{
    0u, 0x80000000u, 0x40000000u, 0x20000000u, 0x10000000u, 0x8000000u, 0x4000000u, 0x2000000u, 0x1000000u, 0x800000u,
    0x400000u, 0x200000u, 0x100000u, 0x80000u, 0x40000u, 0x20000u, 0x10000u, 0x8000u, 0x4000u, 0x2000u, 0x1000u, 0x800u,
    0x400u, 0x200u, 0x100u, 0x80u, 0x40u, 0x20u, 0x10u, 0x8u, 0x4u, 0x2u
};

#ifdef JO_COMPILE_WITH_3D_FOG_SUPPORT
/*
** Fog (see jo_3d_set_fog())
*/

/** @brief Fog curves (see jo_3d_set_fog_curve()): JO_3D_FOG_SMOOTH 3t² - 2t³, JO_3D_FOG_EXPONENTIAL (1 - e^-4t) / (1 - e^-4),
 *  JO_3D_FOG_SQUARED t², times JO_3D_FOG_OPAQUE (JO_3D_FOG_LINEAR: computed) */
static const unsigned short                 __jo_3d_fog_curves[JO_3D_FOG_SQUARED][JO_3D_FOG_CURVE_POINTS] =
{
    {0,  2, 11,  23,  40,  59,  81, 104, 128, 151, 175, 196, 216, 232, 245, 253, 256},
    {0, 58, 103, 138, 165, 186, 203, 215, 225, 233, 239, 244, 248, 251, 253, 255, 256},
    {0,  1,  4,   9,  16,  25,  36,  49,  64,  81, 100, 121, 144, 169, 196, 225, 256}
};

static jo_3d_fog                            __jo_3d_fog = {false, true, 0, 0, 0, 0, {0}, false};
/** @brief The gouraud tables of the fog: address / 8 of the first one, tables of a frame (see JO_3D_CLIP_GOURAUD_SETS) */
static unsigned short                       __jo_3d_fog_tables = 0;
static unsigned int                         __jo_3d_fog_tables_per_frame = 0;
/** @brief First table of the set of the frame (index in the tables of the fog) */
static unsigned int                         __jo_3d_fog_table_base = 0;
/** @brief Tables of the fog used in the frame by the master CPU and by the slave CPU (see jo_3d_frame_table()) */
static volatile unsigned int                __jo_3d_fog_tables_used[2] = {0, 0};
/** @brief Tables of the fog used in the last frame (see jo_3d_get_fog_polygon_count()) */
static unsigned int                         __jo_3d_fog_last_count = 0;
#endif

#ifdef JO_COMPILE_WITH_3D_SMOOTH_LIGHT_SUPPORT
/** @brief The meshes lit at their vertices (see jo_3d_set_mesh_smooth_light()) and their count */
static jo_3d_smooth_light                   __jo_3d_smooth_lights[JO_3D_SMOOTH_LIGHT_MESHES];
static int                                  __jo_3d_smooth_light_count = 0;
/** @brief Their gouraud tables: JO_3D_CLIP_GOURAUD_SETS sets of __jo_3d_smooth_tables_per_frame (one set per frame, the
 *  same turns as the tables of the clipped polygons: the VDP1 draws a frame with its set while the next one is written) */
static unsigned short                       __jo_3d_smooth_tables = 0;
static unsigned int                         __jo_3d_smooth_tables_per_frame = 0;
static unsigned int                         __jo_3d_smooth_table_base = 0;
/** @brief Tables used in the frame by the master CPU and by the slave CPU (see jo_3d_frame_table()) */
static volatile unsigned int                __jo_3d_smooth_tables_used[2] = {0, 0};
#endif

/* State of the master CPU */
static jo_3d_cpu_context                    __jo_3d_master JO_3D_HOT_CONTEXT(1) = {__jo_3d_vertices, JO_3D_MAX_VERTICES, __jo_3d_view, JO_NULL,
                                                              JO_3D_NO_PREVIOUS_KEY, -1, &__jo_vdp1_depth_bias, 0, 0,
                                                              JO_3D_CLIP_GOURAUD_TABLES,
                                                              &__jo_3d_polygon_count, &__jo_3d_vertice_count, &__jo_3d_displayed_polygon_count, false,
                                                              false, 0, JO_NULL, 0, -1, &__jo_3d_guard_band, &__jo_3d_light_direction, 0, 0, 0, 0, -1,
                                                              JO_NULL,
                                                              JO_NULL, 0, &__jo_vdp1_projection_distance, &__jo_vdp1_near_z,
#ifdef JO_COMPILE_WITH_3D_FOG_SUPPORT
                                                              &__jo_3d_fog, 0, 0,
#endif
#ifdef JO_COMPILE_WITH_3D_SMOOTH_LIGHT_SUPPORT
                                                              JO_NULL, 0, 0,
#endif
                                                              0, 0, JO_NULL, 0, JO_NULL, JO_NULL, false, false, JO_NULL, 0, false,
#ifdef JO_COMPILE_WITH_DUAL_CPU_SUPPORT
                                                              false
#endif
                                                             };

/** @brief The depth of __jo_3d_subdivision_near for the next frame: smaller when the budget of this frame was spent, bigger
 *  after JO_3D_SUBDIVISION_NEAR_CALM frames without, by 1/8; and the budget itself (see __jo_3d_subdivision_budget_more) */
static void                                 jo_3d_subdivision_near_update(void)
{
    const bool                              refused = *(volatile bool *)JO_CACHE_THROUGH(&__jo_3d_subdivision_refused);
    int                                     near;
    int                                     more;
    int                                     room;

    more = *(volatile int *)JO_CACHE_THROUGH(&__jo_3d_subdivision_budget_more);
    room = jo_vdp1_command_max() - jo_vdp1_command_count();
    if (room < JO_3D_SUBDIVISION_FULL)
        JO_ZERO(more);
    else if (room < JO_3D_SUBDIVISION_ROOM)
        more -= JO_3D_SUBDIVISION_ROOM - room;
    else if (refused)
        more += room - JO_3D_SUBDIVISION_ROOM;
    more = JO_MAX(0, JO_MIN(more, jo_vdp1_command_max() - JO_3D_SUBDIVISION_ROOM - JO_3D_SUBDIVISION_BUDGET_LEAST));
    *(volatile int *)JO_CACHE_THROUGH(&__jo_3d_subdivision_budget_more) = more;
    near = *(volatile int *)JO_CACHE_THROUGH(&__jo_3d_subdivision_near);
    // (polygons refused with room left in the table: the budget grows, the depth stays)
    if (refused && room <= JO_3D_SUBDIVISION_ROOM)
    {
        near -= JO_MAX(1, JO_DIV_BY_8(near));
        near = JO_MAX(0, near);
        JO_ZERO(__jo_3d_subdivision_calm);
    }
    else if (refused)
        JO_ZERO(__jo_3d_subdivision_calm);
    else if (++__jo_3d_subdivision_calm >= JO_3D_SUBDIVISION_NEAR_CALM)
    {
        near = JO_MIN(JO_3D_SUBDIVISION_NEAR_MOST, near + JO_MAX(JO_3D_SUBDIVISION_NEAR_STEP, JO_DIV_BY_8(near)));
        JO_ZERO(__jo_3d_subdivision_calm);
    }
    *(volatile bool *)JO_CACHE_THROUGH(&__jo_3d_subdivision_refused) = false;
    *(volatile int *)JO_CACHE_THROUGH(&__jo_3d_subdivision_near) = near;
}

void                                        __jo_3d_frame_started(void)
{
    __jo_3d_frame_start_ticks = (unsigned short)jo_time_get_frc();
}

void                                        __jo_3d_frame_computed(void)
{
    // (16 bits: 78 ms, a longer frame is late anyway)
    const unsigned int                      ticks = (unsigned short)(jo_time_get_frc() - __jo_3d_frame_start_ticks);
    const unsigned int                      frame = JO_3D_TICKS_PER_SECOND / (unsigned int)jo_core_get_refresh_rate() *
                                                    (unsigned int)JO_MAX(1, jo_core_get_framerate());
    volatile unsigned char                  * const now = (volatile unsigned char *)JO_CACHE_THROUGH(&__jo_3d_cut_half_pixels);

    ++__jo_3d_cut_frames;
    if (ticks > JO_DIV_BY_16(frame * (*now < JO_3D_CUT_MOST ? JO_3D_CUT_BUSY : JO_3D_CUT_LATE)))
    {
        if (__jo_3d_cut_frames >= JO_3D_CUT_UP_FRAMES && *now < JO_3D_CUT_MOST_LATE)
        {
            ++*now;
            JO_ZERO(__jo_3d_cut_frames);
        }
    }
    else if (ticks < JO_DIV_BY_16(frame * (*now <= JO_3D_CUT_MOST ? JO_3D_CUT_FREE : JO_3D_CUT_IN_TIME)) &&
             __jo_3d_cut_frames >= JO_3D_CUT_DOWN_FRAMES && *now > JO_3D_CUT_LEAST)
    {
        --*now;
        JO_ZERO(__jo_3d_cut_frames);
    }
}

/** @brief Reset the statistics of the frame (Internal usage) */
void                                        __jo_3d_end_frame(void)
{
    // (the view kept by jo_3d_mesh_draw(): compared again with its window at the first object of each frame)
    __jo_vdp1_view_changed = true;
    jo_3d_tile_cache_update();
    jo_3d_subdivision_near_update();
    __jo_3d_tint_new_frame();
    __jo_3d_last_frame_polygon_count = __jo_3d_polygon_count;
    JO_ZERO(__jo_3d_polygon_count);
    JO_ZERO(__jo_3d_vertice_count);
    JO_ZERO(__jo_3d_displayed_polygon_count);
    JO_ZERO(__jo_3d_master.clip_table_count);
    *(volatile unsigned int *)JO_CACHE_THROUGH(&__jo_3d_clip_tables_used[0]) = 0;
    // (the tables of the slave CPU too: a frame without jo_3d_slave_begin() lost them)
    *(volatile unsigned int *)JO_CACHE_THROUGH(&__jo_3d_clip_tables_used[1]) = 0;
    __jo_3d_clip_table_base += JO_3D_CLIP_GOURAUD_TABLES;
    if (__jo_3d_clip_table_base >= JO_3D_CLIP_GOURAUD_TABLES * JO_3D_CLIP_GOURAUD_SETS)
        JO_ZERO(__jo_3d_clip_table_base);
    __jo_3d_master.clip_table_first = __jo_3d_clip_table_base;
    // (the blocks of the cells: the same turns)
    *(volatile unsigned int *)JO_CACHE_THROUGH(&__jo_3d_cell_blocks_used[0]) = 0;
    *(volatile unsigned int *)JO_CACHE_THROUGH(&__jo_3d_cell_blocks_used[1]) = 0;
    __jo_3d_cell_block_base += JO_3D_CELL_SET_BYTES;
    if (__jo_3d_cell_block_base >= JO_3D_CELL_SCRATCH_BYTES)
        JO_ZERO(__jo_3d_cell_block_base);
    __jo_3d_master.cell_block_first = __jo_3d_cell_block_base;
    JO_ZERO(__jo_3d_master.cell_block_count);
#ifdef JO_COMPILE_WITH_3D_FOG_SUPPORT
    // (the tables of the fog: the same turns as the ones of the clipped polygons)
    __jo_3d_fog_last_count = *(volatile unsigned int *)JO_CACHE_THROUGH(&__jo_3d_fog_tables_used[0]) +
                             *(volatile unsigned int *)JO_CACHE_THROUGH(&__jo_3d_fog_tables_used[1]);
    *(volatile unsigned int *)JO_CACHE_THROUGH(&__jo_3d_fog_tables_used[0]) = 0;
    *(volatile unsigned int *)JO_CACHE_THROUGH(&__jo_3d_fog_tables_used[1]) = 0;
    JO_ZERO(__jo_3d_master.fog_table_count);
    __jo_3d_fog_table_base += __jo_3d_fog_tables_per_frame;
    if (__jo_3d_fog_table_base >= __jo_3d_fog_tables_per_frame * JO_3D_CLIP_GOURAUD_SETS)
        JO_ZERO(__jo_3d_fog_table_base);
    __jo_3d_master.fog_table_first = __jo_3d_fog_table_base;
#endif
#ifdef JO_COMPILE_WITH_3D_SMOOTH_LIGHT_SUPPORT
    // (the tables of the light at the vertices: the same turns)
    *(volatile unsigned int *)JO_CACHE_THROUGH(&__jo_3d_smooth_tables_used[0]) = 0;
    *(volatile unsigned int *)JO_CACHE_THROUGH(&__jo_3d_smooth_tables_used[1]) = 0;
    JO_ZERO(__jo_3d_master.smooth_table_count);
    __jo_3d_smooth_table_base += __jo_3d_smooth_tables_per_frame;
    if (__jo_3d_smooth_table_base >= __jo_3d_smooth_tables_per_frame * JO_3D_CLIP_GOURAUD_SETS)
        JO_ZERO(__jo_3d_smooth_table_base);
    __jo_3d_master.smooth_table_first = __jo_3d_smooth_table_base;
#endif
    // (the tables of the slave CPU: taken again by the first jo_3d_slave_begin() of the next frame)
    __jo_3d_slave_tables_taken = false;
    __jo_3d_slave_copy_started = false;
}

/** @brief Squared length of a vector
 *  @param v Vector
 *  @return |v|² in Q16.16 (64 bits)
 */
static  __jo_force_inline long long         jo_3d_squared_length(const jo_pos3D_fixed * const v)
{
    // (the sum unsigned: 3 squares of components over 26755.0 overflowed the signed 64 bits)
    return ((long long)(((unsigned long long)((long long)v->x * v->x) + (unsigned long long)((long long)v->y * v->y) +
                         (unsigned long long)((long long)v->z * v->z)) >> 16));
}

/** @brief Component of a normalized vector: x * inverse / 2^shift, rounded toward zero like a division
 *  @param x Component
 *  @param inverse 2^(shift + 16) / length, rounded up
 *  @param shift 22 or 30 (constant: the SH-2 has no variable shift)
 *  @return x / length (Q16.16)
 */
static  __jo_force_inline jo_fixed          jo_3d_normalize_component(const jo_fixed x, const jo_fixed inverse, const int shift)
{
    long long                               product;

    product = (long long)x * inverse;
    if (product < 0)
        product += ((long long)1 << shift) - 1;
    return ((jo_fixed)(product >> shift));
}

/** @brief Normalize a vector
 *  @param v Vector (input and output)
 *  @remarks A null vector is not changed
 */
static void                                 jo_3d_normalize(jo_pos3D_fixed *v)
{
    long long                               len2;
    jo_fixed                                len;
    jo_fixed                                inverse;

    len2 = jo_3d_squared_length(v);
    if (len2 < JO_FIXED_1)
    {
        // A vector shorter than 1.0: its squared length has less than 16 bits, the square root was up to 41 % off (the right
        // axis of a camera that looks almost straight down stretched the picture). 16 times longer, the same direction (x 256
        // could jump over the range [1.0, 181.0) and loop with the >> 8 below)
        if ((v->x != 0 || v->y != 0 || v->z != 0) && JO_ABS(v->x) < 0x10000 && JO_ABS(v->y) < 0x10000 && JO_ABS(v->z) < 0x10000)
        {
            v->x <<= 4;
            v->y <<= 4;
            v->z <<= 4;
            jo_3d_normalize(v);
        }
        return;
    }
    if (len2 > JO_FIXED_MAX)
    {
        v->x = jo_shift_right8(v->x);
        v->y = jo_shift_right8(v->y);
        v->z = jo_shift_right8(v->z);
        jo_3d_normalize(v);
        return;
    }
    if ((len = jo_fixed_sqrt((jo_fixed)len2)) == 0)
        return;
    // One division and 3 multiplications instead of 3 divisions (39 cycles each). len < 182.0 (len2 <= JO_FIXED_MAX).
    // The inverse has 22 to 30 significant bits: the result is the same as the division, rarely 1/65536 lower or higher
    if (len >= JO_FIXED_1)
    {
        // inverse = 2^46 / len, rounded up (2^22 to 2^30)
        JO_SH2_DVSR = len;
        JO_SH2_DVDNTH = 1 << 14;
        JO_SH2_DVDNTL = len - 1;
        inverse = (jo_fixed)JO_SH2_QUOTIENT;
        v->x = jo_3d_normalize_component(v->x, inverse, 30);
        v->y = jo_3d_normalize_component(v->y, inverse, 30);
        v->z = jo_3d_normalize_component(v->z, inverse, 30);
    }
    else if (len >= 256)
    {
        // inverse = 2^38 / len, rounded up (2^22 to 2^30)
        JO_SH2_DVSR = len;
        JO_SH2_DVDNTH = 1 << 6;
        JO_SH2_DVDNTL = len - 1;
        inverse = (jo_fixed)JO_SH2_QUOTIENT;
        v->x = jo_3d_normalize_component(v->x, inverse, 22);
        v->y = jo_3d_normalize_component(v->y, inverse, 22);
        v->z = jo_3d_normalize_component(v->z, inverse, 22);
    }
    else
    {
        // Very short vector (length < 1/256): the inverse would not fit in 32 bits
        v->x = jo_fixed_div(v->x, len);
        v->y = jo_fixed_div(v->y, len);
        v->z = jo_fixed_div(v->z, len);
    }
}

/*
** Matrix
*/

/** @brief Set a matrix to the identity
 *  @param m Matrix
 */
static void                                 jo_3d_set_identity(jo_3d_matrix m)
{
    m[0][0] = JO_FIXED_1;
    m[0][1] = JO_FIXED_0;
    m[0][2] = JO_FIXED_0;
    m[1][0] = JO_FIXED_0;
    m[1][1] = JO_FIXED_1;
    m[1][2] = JO_FIXED_0;
    m[2][0] = JO_FIXED_0;
    m[2][1] = JO_FIXED_0;
    m[2][2] = JO_FIXED_1;
    m[3][0] = JO_FIXED_0;
    m[3][1] = JO_FIXED_0;
    m[3][2] = JO_FIXED_0;
}

/** @brief Set the current matrix to the identity (Internal usage) */
void                                        __jo_3d_reset_matrix(void)
{
#ifdef JO_DEBUG
    // (a jo_3d_push_matrix() of the previous frame without its jo_3d_pop_matrix(): the matrices of this frame are drawn
    // from the identity anyway, but the stack fills up frame after frame)
    if (__jo_3d_matrix_level != 0 || __jo_3d_matrix_overflow != 0)
    {
        jo_core_error("jo_3d_pop_matrix() missing: %d matrix left at the end of the frame",
                      __jo_3d_matrix_level + __jo_3d_matrix_overflow);
        __jo_3d_matrix_level = 0;
        __jo_3d_matrix_overflow = 0;
    }
#endif
    jo_3d_set_identity(JO_3D_CURRENT_MATRIX);
    JO_3D_CURRENT_ROTATION = true;
}

JO_3D_HOT_CODE(01) void                                        jo_3d_push_matrix(void)
{
#ifdef JO_DEBUG
    if (__jo_3d_matrix_level >= JO_3D_MATRIX_STACK_DEPTH - 1)
        jo_core_error("Too many jo_3d_push_matrix()");
#endif
    if (__jo_3d_matrix_level >= JO_3D_MATRIX_STACK_DEPTH - 1)
    {
        ++__jo_3d_matrix_overflow;
        return;
    }
    jo_3d_copy_matrix(__jo_3d_matrix_stack[__jo_3d_matrix_level + 1], (const jo_fixed (*)[3])__jo_3d_matrix_stack[__jo_3d_matrix_level]);
    __jo_3d_matrix_rotation[__jo_3d_matrix_level + 1] = __jo_3d_matrix_rotation[__jo_3d_matrix_level];
    ++__jo_3d_matrix_level;
}

void                                        jo_3d_pop_matrix(void)
{
#ifdef JO_DEBUG
    if (__jo_3d_matrix_level <= 0 && __jo_3d_matrix_overflow == 0)
    {
        jo_core_error("Too many jo_3d_pop_matrix()");
        return;
    }
#endif
    // (the pop of a refused push: the level stays, the stack stays balanced)
    if (__jo_3d_matrix_overflow > 0)
    {
        --__jo_3d_matrix_overflow;
        return;
    }
    if (__jo_3d_matrix_level <= 0)
        return;
    --__jo_3d_matrix_level;
}

/** @brief Copy the 3 axes of a matrix by column (contiguous values for jo_fixed_dot())
 *  @param m Matrix
 *  @param columns Output: columns[i] = { m[0][i], m[1][i], m[2][i] }
 */
static  __jo_force_inline void              jo_3d_get_columns(jo_fixed (* const m)[3], jo_fixed columns[3][3])
{
    register int                            i;

    for (JO_ZERO(i); i < 3; ++i)
    {
        columns[i][0] = m[0][i];
        columns[i][1] = m[1][i];
        columns[i][2] = m[2][i];
    }
}

/** @brief Transform a vector by the 3 axes of a matrix (without the translation)
 *  @param columns Columns of the matrix (see jo_3d_get_columns())
 *  @param in Vector
 *  @param out Transformed vector (output)
 */
static  __jo_force_inline void              jo_3d_transform_vector(jo_fixed columns[3][3], const jo_fixed * const in, jo_fixed * const out)
{
    out[0] = jo_fixed_dot(in, columns[0]);
    out[1] = jo_fixed_dot(in, columns[1]);
    out[2] = jo_fixed_dot(in, columns[2]);
}

/** @brief Translate a matrix (see __jo_3d_translate())
 *  @remarks The sums of the products on 64 bits, then the middle 32 bits: the result of jo_fixed_dot() (the multiply and
 *  accumulate unit), without the copy of the columns of the matrix
 */
static void                                 jo_3d_matrix_translate(jo_fixed (* const m)[3], const jo_fixed x, const jo_fixed y, const jo_fixed z)
{
    const jo_fixed                          translation[3] = {x, y, z};
    register int                            i;

    for (JO_ZERO(i); i < 3; ++i)
    {
        const jo_fixed                      *axis = translation;
        const jo_fixed                      *column = &m[0][i];
        jo_fixed                            high;
        jo_fixed                            delta;

        // MAC.L advances four bytes. Skip the other two columns to reach the next row.
#ifdef JO_PC
        (void)high;
        delta = (jo_fixed)(__jo_pc_mac(axis, column, 3, 3) >> 16);
#else
        __asm__ ("clrmac\n\t"
                 "mac.l @%2+, @%3+\n\t"
                 "add #8, %3\n\t"
                 "mac.l @%2+, @%3+\n\t"
                 "add #8, %3\n\t"
                 "mac.l @%2+, @%3+\n\t"
                 "sts mach, %0\n\t"
                 "sts macl, %1\n\t"
                 "xtrct %0, %1"
                 : "=&r" (high), "=&r" (delta), "+r" (axis), "+r" (column)
                 : "m" (translation)
                 : "mach", "macl", "memory");
#endif
        m[3][i] += delta;
    }
}

void                                        __jo_3d_translate(const jo_fixed x, const jo_fixed y, const jo_fixed z)
{
    jo_3d_matrix_translate(JO_3D_CURRENT_MATRIX, x, y, z);
}

/** @brief Scale a matrix (see __jo_3d_scale()) */
static void                                 jo_3d_matrix_scale(jo_fixed (* const m)[3], const jo_fixed x, const jo_fixed y, const jo_fixed z)
{
    // (a scale of 1, jo_3d_restore_scale() for instance: the products would not change the matrix)
    if (x == JO_FIXED_1 && y == JO_FIXED_1 && z == JO_FIXED_1)
        return;
    m[0][0] = jo_fixed_mult(m[0][0], x);
    m[0][1] = jo_fixed_mult(m[0][1], x);
    m[0][2] = jo_fixed_mult(m[0][2], x);
    m[1][0] = jo_fixed_mult(m[1][0], y);
    m[1][1] = jo_fixed_mult(m[1][1], y);
    m[1][2] = jo_fixed_mult(m[1][2], y);
    m[2][0] = jo_fixed_mult(m[2][0], z);
    m[2][1] = jo_fixed_mult(m[2][1], z);
    m[2][2] = jo_fixed_mult(m[2][2], z);
}

void                                        __jo_3d_scale(const jo_fixed x, const jo_fixed y, const jo_fixed z)
{
    jo_3d_matrix_scale(JO_3D_CURRENT_MATRIX, x, y, z);
    JO_3D_CURRENT_ROTATION = false;
}

/* Keep the middle 32 bits of each Q32 product before adding or subtracting. */
static __jo_force_inline jo_fixed          jo_3d_rotation_mult(const jo_fixed x, const jo_fixed y)
{
    jo_fixed                                high;
    jo_fixed                                product;

#ifdef JO_PC
    (void)high;
    product = (jo_fixed)(((long long)x * y) >> 16);
#else
    __asm__ ("dmuls.l %2, %3\n\t"
             "sts mach, %0\n\t"
             "sts macl, %1\n\t"
             "xtrct %0, %1"
             : "=&r" (high), "=&r" (product)
             : "r" (x), "r" (y)
             : "mach", "macl");
#endif
    return (product);
}

/** @brief Rotate 2 rows of a matrix: a' = a cos + b sin, b' = b cos - a sin, each sum of 2 products on 64 bits, then its
 *  middle 32 bits (the multiply and accumulate unit: 2 products in 7 cycles on a console, 22 one by one)
 *  @param a First row (3 values)
 *  @param b Second row (3 values)
 *  @param s Sine (Q16.16)
 *  @param c Cosine (Q16.16)
 *  @remarks One copy of the code for the 3 axes (an object turned on 2 axes ran 2 copies of 12 products: 40 lines of the 256
 *           of the cache of the CPU). The result of a product is read 4 cycles after its start on the console: the loads, the
 *           sums and the stores of the loop are placed in that wait
 */
#ifdef JO_PC
static void                                 __jo_3d_rotate_rows(jo_fixed * const a, jo_fixed * const b, const jo_fixed s, const jo_fixed c)
{
    jo_fixed                                va;
    jo_fixed                                vb;
    register int                            i;

    for (JO_ZERO(i); i < 3; ++i)
    {
        va = a[i];
        vb = b[i];
        a[i] = (jo_fixed)(((long long)va * c + (long long)vb * s) >> 16);
        b[i] = (jo_fixed)(((long long)vb * c - (long long)va * s) >> 16);
    }
}
#else
extern void                                 __jo_3d_rotate_rows(jo_fixed * const a, jo_fixed * const b, const jo_fixed s, const jo_fixed c);
__asm__(
"    .pushsection .text.jo_hot.08,\"ax\",@progbits\n"
"    .align 2\n"
"    .global ___jo_3d_rotate_rows\n"
"___jo_3d_rotate_rows:\n"
"    neg r6, r0\n"
"    mov.l r7, @-r15\n"                /* the factors on the stack: cos, sin, -sin, cos */
"    mov.l r0, @-r15\n"
"    mov.l r6, @-r15\n"
"    mov.l r7, @-r15\n"
"    mov r15, r2\n"
"    mov #3, r3\n"
"1:  clrmac\n"
"    mac.l @r4+, @r2+\n"               /* a x cos */
"    mac.l @r5+, @r2+\n"               /* + b x sin */
"    add #-4, r4\n"
"    add #-4, r5\n"
"    sts mach, r0\n"
"    sts macl, r1\n"
"    clrmac\n"
"    mac.l @r4+, @r2+\n"               /* a x -sin */
"    mac.l @r5+, @r2+\n"               /* + b x cos */
"    xtrct r0, r1\n"
"    add #-16, r2\n"
"    mov.l r1, @-r4\n"
"    add #4, r4\n"
"    sts mach, r0\n"
"    sts macl, r1\n"
"    xtrct r0, r1\n"
"    mov.l r1, @-r5\n"
"    dt r3\n"
"    bf/s 1b\n"
"    add #4, r5\n"
"    rts\n"
"    add #16, r15\n"
"    .popsection\n"
);
#endif

/** @brief Rotate the rows a and b of a matrix by an angle (see __jo_3d_rotate_rows()) */
static  __jo_force_inline void              jo_3d_matrix_rotate_rows(jo_fixed (* const m)[3], const int a, const int b, const jo_angle angle)
{
    jo_fixed                                s;
    jo_fixed                                c;

    jo_sincos_angle(angle, &s, &c);
    __jo_3d_rotate_rows(m[a], m[b], s, c);
}

/** @brief Rotate a matrix (see __jo_3d_rotate()) */
JO_3D_HOT_CODE(03) static __attribute__((noinline)) void       jo_3d_matrix_rotate(jo_fixed (* const m)[3], const int axis, const jo_angle angle)
{
    if (angle == 0)
        return;
    // Rotation in the plane of the 2 other axes (X: Y->Z, Y: Z->X, Z: X->Y)
    jo_3d_matrix_rotate_rows(m, axis == JO_3D_AXIS_Z ? JO_3D_AXIS_X : axis + 1, axis == JO_3D_AXIS_X ? JO_3D_AXIS_Z : axis - 1, angle);
}

void                                        __jo_3d_rotate(const int axis, const jo_angle angle)
{
    jo_3d_matrix_rotate(JO_3D_CURRENT_MATRIX, axis, angle);
}

void                                        __jo_3d_bone_matrix(jo_fixed (* const out)[3], const jo_fixed (* const parent)[3],
                                                                const jo_pos3D_fixed * const pivot, const jo_angle * const angles)
{
    jo_3d_copy_matrix(out, parent);
    // Around the joint: around X, then Y, then Z of the parent (the matrix is multiplied on the right: Z first)
    if ((angles[0] | angles[1] | angles[2]) == 0)
        return;
    jo_3d_matrix_translate(out, pivot->x, pivot->y, pivot->z);
    // (the rows of jo_3d_matrix_rotate(): Z turns X->Y, Y turns Z->X, X turns Y->Z)
    if (angles[2] != 0)
        jo_3d_matrix_rotate_rows(out, 0, 1, angles[2]);
    if (angles[1] != 0)
        jo_3d_matrix_rotate_rows(out, 2, 0, angles[1]);
    if (angles[0] != 0)
        jo_3d_matrix_rotate_rows(out, 1, 2, angles[0]);
    jo_3d_matrix_translate(out, -pivot->x, -pivot->y, -pivot->z);
}

/** @brief Where jo_3d_view_to_screen() puts what is farther on a side than a jo_fixed can hold */
# define JO_3D_FARTHEST_PIXEL               (0x7FFFFFFF)

jo_fixed                                    (*__jo_3d_current_matrix(void))[3]
{
    // (the caller can write in it)
    JO_3D_CURRENT_ROTATION = false;
    return (JO_3D_CURRENT_MATRIX);
}

void                                        jo_3d_transform_point_by(const jo_fixed (* const m)[3], const jo_pos3D_fixed * const in,
                                                                     jo_pos3D_fixed * const out)
{
    jo_fixed                                columns[3][3];

    jo_3d_get_columns((jo_fixed (*)[3])m, columns);
    jo_3d_transform_vector(columns, (const jo_fixed *)in, (jo_fixed *)out);
    out->x += m[3][0];
    out->y += m[3][1];
    out->z += m[3][2];
}

void                                        jo_3d_transform_point(const jo_pos3D_fixed * const in, jo_pos3D_fixed *out)
{
    jo_fixed                                (*m)[3];
    jo_fixed                                columns[3][3];

    m = JO_3D_CURRENT_MATRIX;
    jo_3d_get_columns(m, columns);
    jo_3d_transform_vector(columns, (const jo_fixed *)in, (jo_fixed *)out);
    out->x += m[3][0];
    out->y += m[3][1];
    out->z += m[3][2];
}

/** @brief A product limited to what a jo_fixed holds */
static __jo_force_inline jo_fixed           jo_3d_limited_product(const jo_fixed a, const jo_fixed b)
{
    const long long                         product = (long long)a * b;
    const int                               high = (int)(product >> 32);

    if (high != (short)high)
        return (high < 0 ? -JO_3D_FARTHEST_PIXEL : JO_3D_FARTHEST_PIXEL);
    return ((jo_fixed)(product >> 16));
}

bool                                        jo_3d_view_to_screen(const jo_pos3D_fixed * const view, jo_pos3D_fixed * const place)
{
    const jo_fixed                          z = view->z;
    const jo_fixed                          scale = jo_fixed_div(jo_3d_get_projection_distance(), JO_MAX(z, JO_FIXED_1));

    place->x = jo_3d_limited_product(view->x, scale);
    place->y = jo_3d_limited_product(view->y, scale);
    place->z = z;
    return (z > __jo_vdp1_near_clip());
}

bool                                        jo_3d_point_to_screen(const jo_pos3D_fixed * const point, jo_pos3D_fixed * const place)
{
    jo_3d_transform_point(point, place);
    return (jo_3d_view_to_screen(place, place));
}

void                                        jo_3d_get_matrix(jo_fixed *m)
{
    // (12 words: copied here, not by the call of jo_memcpy() (each bone of a skeleton, see jo_3d_model_pose_bone()))
    jo_3d_copy_matrix((jo_fixed (*)[3])m, (const jo_fixed (*)[3])JO_3D_CURRENT_MATRIX);
}

static void                                 jo_3d_multiply_matrix(jo_fixed (* const c)[3], jo_3d_matrix m);
static bool                                 jo_3d_matrix_is_rotation(jo_fixed (* const m)[3]);

/** @brief See jo_3d_reflect_matrix()
 *  @param c Matrix reflected (the current matrix of the master CPU or of the slave CPU)
 */
static void                                 jo_3d_reflect(jo_fixed (* const c)[3], const jo_pos3D_fixed * const normal, const jo_fixed distance)
{
    jo_3d_matrix                            r;
    jo_fixed                                columns[3][3];
    jo_fixed                                offset[3];
    const jo_fixed                          *n;
    int                                     i;
    int                                     j;

    // Reflection through the plane n.p = d: p' = p - 2 (n.p - d) n, the matrix I - 2 n n^T and the translation 2 d n
    n = (const jo_fixed *)normal;
    for (i = 0; i < 3; ++i)
    {
        for (j = 0; j < 3; ++j)
            r[i][j] = (i == j ? JO_FIXED_1 : 0) - 2 * jo_fixed_mult(n[i], n[j]);
        r[3][i] = jo_fixed_mult(distance, n[i]);
    }
    // (the translation d n added twice in the view space: 2 d n overflowed for a plane at 16384 units or more from the
    // origin, the reflection of a mirror of a big level was at a wrong place. The camera is near the plane: its
    // translation added first, each half fits)
    jo_3d_get_columns(c, columns);
    jo_3d_transform_vector(columns, r[3], offset);
    jo_3d_multiply_matrix(c, r);
    c[3][0] += offset[0];
    c[3][1] += offset[1];
    c[3][2] += offset[2];
}

void                                        jo_3d_reflect_matrix(const jo_pos3D_fixed * const normal, const jo_fixed distance)
{
    jo_3d_reflect(JO_3D_CURRENT_MATRIX, normal, distance);
    JO_3D_CURRENT_ROTATION = false;
}

/** @brief See jo_3d_place_matrix()
 *  @param c Matrix (the current matrix of the master CPU or of the slave CPU)
 */
static void                                 jo_3d_place(jo_fixed (* const c)[3], const jo_pos3D_fixed * const position,
                                                        const jo_pos3D_fixed * const x_axis, const jo_pos3D_fixed * const y_axis,
                                                        const jo_pos3D_fixed * const z_axis)
{
    jo_3d_matrix                            m;

    m[0][0] = x_axis->x;
    m[0][1] = x_axis->y;
    m[0][2] = x_axis->z;
    m[1][0] = y_axis->x;
    m[1][1] = y_axis->y;
    m[1][2] = y_axis->z;
    m[2][0] = z_axis->x;
    m[2][1] = z_axis->y;
    m[2][2] = z_axis->z;
    m[3][0] = position->x;
    m[3][1] = position->y;
    m[3][2] = position->z;
    jo_3d_multiply_matrix(c, m);
}

void                                        jo_3d_place_matrix(const jo_pos3D_fixed * const position, const jo_pos3D_fixed * const x_axis,
                                                               const jo_pos3D_fixed * const y_axis, const jo_pos3D_fixed * const z_axis)
{
    jo_3d_place(JO_3D_CURRENT_MATRIX, position, x_axis, y_axis, z_axis);
    JO_3D_CURRENT_ROTATION = false;
}

/** @brief See jo_3d_rotate_matrix_axis()
 *  @param c Matrix (the current matrix of the master CPU or of the slave CPU)
 */
static void                                 jo_3d_rotate_around(jo_fixed (* const c)[3], const jo_pos3D_fixed * const axis, const jo_angle angle)
{
    const jo_fixed                          *n = (const jo_fixed *)axis;
    jo_3d_matrix                            m;
    jo_fixed                                sine;
    jo_fixed                                cosine;
    jo_fixed                                part;
    int                                     i;
    int                                     j;

    if (angle == 0)
        return;
    jo_sincos_angle(angle, &sine, &cosine);
    // Each axis i of the object turned: cos i + (1 - cos) (n.i) n + sin n x i
    for (JO_ZERO(i); i < 3; ++i)
    {
        part = jo_fixed_mult(JO_FIXED_1 - cosine, n[i]);
        for (JO_ZERO(j); j < 3; ++j)
            m[i][j] = jo_fixed_mult(part, n[j]);
        m[i][i] += cosine;
        JO_ZERO(m[3][i]);
    }
    part = jo_fixed_mult(sine, n[0]);
    m[1][2] += part;
    m[2][1] -= part;
    part = jo_fixed_mult(sine, n[1]);
    m[2][0] += part;
    m[0][2] -= part;
    part = jo_fixed_mult(sine, n[2]);
    m[0][1] += part;
    m[1][0] -= part;
    jo_3d_multiply_matrix(c, m);
}

void                                        jo_3d_rotate_matrix_axis(const jo_pos3D_fixed * const axis, const jo_angle angle)
{
    jo_3d_rotate_around(JO_3D_CURRENT_MATRIX, axis, angle);
    // (an axis that is not a unit vector: the light measures the matrix)
    JO_3D_CURRENT_ROTATION = false;
}

void                                        jo_3d_set_mirror(const bool mirror)
{
    __jo_3d_master.mirror = mirror;
    if (mirror)
        __jo_pc_mirror();
}

/** @brief The depth bias before jo_3d_floor_reflection_begin() */
static int                                  __jo_3d_reflection_bias;

void                                        jo_3d_floor_reflection_begin(const jo_fixed floor_y, const int depth_bias)
{
    jo_pos3D_fixed                          up;

    up.x = 0;
    up.y = -JO_FIXED_1;
    up.z = 0;
    __jo_3d_reflection_bias = jo_3d_get_depth_bias();
    jo_3d_push_matrix();
    jo_3d_reflect_matrix(&up, -floor_y);
    jo_3d_set_mirror(true);
    jo_3d_set_depth_bias(depth_bias);
}

void                                        jo_3d_floor_reflection_end(void)
{
    jo_3d_set_depth_bias(__jo_3d_reflection_bias);
    jo_3d_set_mirror(false);
    jo_3d_pop_matrix();
}

void                                        jo_3d_view_to_world(const jo_pos3D_fixed * const eye, const int yaw, const int pitch,
                                                                const jo_pos3D_fixed * const view, jo_pos3D_fixed * const world)
{
    jo_fixed                                cp;
    jo_fixed                                sp;
    jo_fixed                                cy;
    jo_fixed                                sy;
    const jo_fixed                          vx = view->x;
    jo_fixed                                fy;
    jo_fixed                                fz;

    jo_sincos(pitch, &sp, &cp);
    jo_sincos(yaw, &sy, &cy);
    // (around X by the pitch, then around Y by the yaw)
    fy = jo_fixed_mult(view->y, cp) + jo_fixed_mult(view->z, sp);
    fz = jo_fixed_mult(view->z, cp) - jo_fixed_mult(view->y, sp);
    world->x = jo_fixed_mult(vx, cy) + jo_fixed_mult(fz, sy);
    world->y = fy;
    world->z = jo_fixed_mult(fz, cy) - jo_fixed_mult(vx, sy);
    if (eye != JO_NULL)
    {
        world->x += eye->x;
        world->y += eye->y;
        world->z += eye->z;
    }
}

void                                        jo_3d_world_to_view(const jo_pos3D_fixed * const eye, const int yaw, const int pitch,
                                                                const jo_pos3D_fixed * const world, jo_pos3D_fixed * const view)
{
    jo_fixed                                cp;
    jo_fixed                                sp;
    jo_fixed                                cy;
    jo_fixed                                sy;
    jo_fixed                                dx;
    jo_fixed                                dy;
    jo_fixed                                dz;
    jo_fixed                                fz;

    jo_sincos(pitch, &sp, &cp);
    jo_sincos(yaw, &sy, &cy);
    dx = world->x;
    dy = world->y;
    dz = world->z;
    if (eye != JO_NULL)
    {
        dx -= eye->x;
        dy -= eye->y;
        dz -= eye->z;
    }
    // (back around Y by the yaw, then around X by the pitch)
    fz = jo_fixed_mult(dx, sy) + jo_fixed_mult(dz, cy);
    view->x = jo_fixed_mult(dx, cy) - jo_fixed_mult(dz, sy);
    view->z = jo_fixed_mult(dy, sp) + jo_fixed_mult(fz, cp);
    view->y = jo_fixed_mult(dy, cp) - jo_fixed_mult(fz, sp);
}

/** @brief Multiply a matrix by m (c = c * m)
 *  @param c Matrix (the current matrix of the master CPU or of the slave CPU)
 *  @param m Matrix
 */
static void                                 jo_3d_multiply_matrix(jo_fixed (* const c)[3], jo_3d_matrix m)
{
    jo_fixed                                columns[3][3];
    jo_fixed                                translation[3];
    register int                            row;

    // The axes are copied, so the current matrix can be overwritten row by row
    jo_3d_get_columns(c, columns);
    translation[0] = c[3][0];
    translation[1] = c[3][1];
    translation[2] = c[3][2];
    for (JO_ZERO(row); row < 4; ++row)
        jo_3d_transform_vector(columns, m[row], c[row]);
    c[3][0] += translation[0];
    c[3][1] += translation[1];
    c[3][2] += translation[2];
}

void                                        __jo_3d_look_at(const jo_fixed * const camera, const jo_fixed * const target, const jo_angle z_angle)
{
    // (the vertical screen: the view turned by a quarter of a turn, see jo_tate_set())
    const jo_angle                          angle = __jo_tate_angle(z_angle);
    jo_pos3D_fixed                          f;
    jo_pos3D_fixed                          r;
    jo_pos3D_fixed                          u;
    jo_pos3D_fixed                          up;
    jo_3d_matrix                            v;
    jo_3d_matrix                            roll;
    jo_fixed                                s;
    jo_fixed                                c;

    f.x = target[0] - camera[0];
    f.y = target[1] - camera[1];
    f.z = target[2] - camera[2];
    jo_3d_normalize(&f);
    // World "up" is -Y (Y goes down)
    up.x = JO_FIXED_0;
    up.y = -JO_FIXED_1;
    up.z = JO_FIXED_0;
    if (f.x == 0 && f.z == 0)
    {
        up.y = JO_FIXED_0;
        up.z = JO_FIXED_1;
    }
    // r = f x up
    r.x = jo_fixed_mult(f.y, up.z) - jo_fixed_mult(f.z, up.y);
    r.y = jo_fixed_mult(f.z, up.x) - jo_fixed_mult(f.x, up.z);
    r.z = jo_fixed_mult(f.x, up.y) - jo_fixed_mult(f.y, up.x);
    jo_3d_normalize(&r);
    // u = f x r
    u.x = jo_fixed_mult(f.y, r.z) - jo_fixed_mult(f.z, r.y);
    u.y = jo_fixed_mult(f.z, r.x) - jo_fixed_mult(f.x, r.z);
    u.z = jo_fixed_mult(f.x, r.y) - jo_fixed_mult(f.y, r.x);
    // View matrix: rows r, u, f
    v[0][0] = r.x;
    v[0][1] = u.x;
    v[0][2] = f.x;
    v[1][0] = r.y;
    v[1][1] = u.y;
    v[1][2] = f.y;
    v[2][0] = r.z;
    v[2][1] = u.z;
    v[2][2] = f.z;
    v[3][0] = -jo_fixed_dot((const jo_fixed *)&r, camera);
    v[3][1] = -jo_fixed_dot((const jo_fixed *)&u, camera);
    v[3][2] = -jo_fixed_dot((const jo_fixed *)&f, camera);
    if (angle)
    {
        // Roll around the view axis
        jo_3d_set_identity(roll);
        s = jo_sin_angle(angle);
        c = jo_cos_angle(angle);
        roll[0][0] = c;
        roll[0][1] = s;
        roll[1][0] = -s;
        roll[1][1] = c;
        jo_3d_multiply_matrix(JO_3D_CURRENT_MATRIX, roll);
    }
    jo_3d_multiply_matrix(JO_3D_CURRENT_MATRIX, v);
    JO_3D_CURRENT_ROTATION = jo_3d_matrix_is_rotation(JO_3D_CURRENT_MATRIX);
    __jo_pc_looks_from(JO_3D_CURRENT_MATRIX[0]);
}

void                                        jo_3d_look_from_axes(const jo_pos3D_fixed * const eye, const jo_pos3D_fixed * const right,
                                                                 const jo_pos3D_fixed * const down, const jo_pos3D_fixed * const forward)
{
    jo_3d_matrix                            v;

    v[0][0] = right->x;
    v[0][1] = down->x;
    v[0][2] = forward->x;
    v[1][0] = right->y;
    v[1][1] = down->y;
    v[1][2] = forward->y;
    v[2][0] = right->z;
    v[2][1] = down->z;
    v[2][2] = forward->z;
    v[3][0] = -jo_fixed_dot((const jo_fixed *)right, (const jo_fixed *)eye);
    v[3][1] = -jo_fixed_dot((const jo_fixed *)down, (const jo_fixed *)eye);
    v[3][2] = -jo_fixed_dot((const jo_fixed *)forward, (const jo_fixed *)eye);
    jo_3d_multiply_matrix(JO_3D_CURRENT_MATRIX, v);
    JO_3D_CURRENT_ROTATION = jo_3d_matrix_is_rotation(JO_3D_CURRENT_MATRIX);
    __jo_pc_looks_from(JO_3D_CURRENT_MATRIX[0]);
}

/*
** Projection & light
*/

/** @brief The angle of view (see __jo_3d_set_screen_mode()) */
static jo_angle                             __jo_3d_perspective_angle = JO_DEG_TO_ANGLE(JO_3D_DEFAULT_PERSPECTIVE_ANGLE);

void                                        __jo_3d_set_perspective(const jo_angle angle)
{
    jo_fixed                                s;
    jo_fixed                                c;

    __jo_3d_perspective_angle = angle;
    s = jo_sin_angle((jo_angle)(angle >> 1));
    c = jo_cos_angle((jo_angle)(angle >> 1));
    if (s <= 0)
        s = 1;
    // Distance between the eye and the screen: (screen width / 2) / tan(angle / 2)
    // (the divider of the CPU instead of a 64 bits division: the same quotient, (width / 2) x c < 2^31)
#ifdef JO_PC
    __jo_vdp1_projection_distance = jo_fixed_div(jo_pc_projection_width_2() * c, s);
#else
    __jo_vdp1_projection_distance = jo_fixed_div(__jo_screen.width_2 * c, s);
#endif
    __jo_pc_projection(__jo_vdp1_projection_distance);
    __jo_vdp1_update_near_clip();
}

void                                        __jo_3d_set_screen_mode(void)
{
    __jo_3d_set_perspective(__jo_3d_perspective_angle);
}

void                                        __jo_3d_light(const jo_pos3D_fixed * const light)
{
    jo_fixed                                columns[3][3];

    // Light direction in view space. The vector is not normalized (it should be a unit vector)
    jo_3d_get_columns(JO_3D_CURRENT_MATRIX, columns);
    jo_3d_transform_vector(columns, (const jo_fixed *)light, (jo_fixed *)&__jo_3d_light_direction);
    __jo_pc_game_light(__jo_3d_light_direction.x, __jo_3d_light_direction.y, __jo_3d_light_direction.z);
}

void                                        jo_3d_get_light_and_eye_in_object(jo_vector_fixed * const light, jo_vector_fixed * const eye)
{
    jo_fixed                                (*m)[3];
    jo_fixed                                squared;
    jo_fixed                                l[3];
    jo_fixed                                e[3];
    jo_vector_fixed                         direction;
    register int                            i;

    // (the row i of the matrix: the axis i of the object in the view; a vector of the view in the object: its products with
    // the rows, divided by their squared length; the camera, at the origin of the view: minus the translation)
    m = JO_3D_CURRENT_MATRIX;
    for (JO_ZERO(i); i < 3; ++i)
    {
        squared = jo_fixed_dot(m[i], m[i]);
        if (squared <= 0)
            squared = JO_FIXED_1;
        if (light != JO_NULL)
            l[i] = jo_fixed_div(jo_fixed_dot(m[i], (const jo_fixed *)&__jo_3d_light_direction), squared);
        e[i] = -jo_fixed_div(jo_fixed_dot(m[i], m[3]), squared);
    }
    eye->x = e[0];
    eye->y = e[1];
    eye->z = e[2];
    if (light == JO_NULL)
        return;
    direction.x = l[0];
    direction.y = l[1];
    direction.z = l[2];
    jo_vector_fixed_normalize(&direction, light);
}

/*
** Polygons
*/

/** @brief Lighting context for the polygons of one object (computed once by __jo_3d_draw()) */
typedef struct
{
    bool                                    ready;
    bool                                    uniform_scale;
    jo_pos3D_fixed                          light;          // Light direction in model space (scaled)
    jo_fixed                                inverse_scale;  // 1 / scale of the matrix
    jo_fixed                                columns[3][3];  // Columns of the matrix (see jo_3d_get_columns())
    jo_fixed                                (*matrix)[3];   // Matrix of the object
    const jo_pos3D_fixed                    *direction;     // Light direction in view space (see jo_3d_cpu_context)
    bool                                    rotation;       // The matrix is known as a rotation (see jo_3d_cpu_context.rotation)
    bool                                    columns_ready;  // columns is filled (only for a normal lit the general way)
}                                           jo_3d_light_context;

/** @brief Dot product of 2 vectors of 3 jo_fixed in Q32, summed on 64 bits by the MAC unit
 *  @param a Vector
 *  @param b Vector
 *  @param high Output: high word of the sum
 *  @param low Output: low word of the sum
 */
static  __jo_force_inline void              jo_3d_mac_dot(const jo_fixed * const a, const jo_fixed * const b, unsigned int * const high, unsigned int * const low)
{
    const jo_fixed                          *p;
    const jo_fixed                          *q;

    p = a;
    q = b;
#ifdef JO_PC
    {
        const unsigned long long            sum = (unsigned long long)__jo_pc_mac(p, q, 3, 1);

        *high = (unsigned int)(sum >> 32);
        *low = (unsigned int)sum;
    }
#else
    __asm__ ("clrmac\n\t"
             "mac.l @%2+, @%3+\n\t"
             "mac.l @%2+, @%3+\n\t"
             "mac.l @%2+, @%3+\n\t"
             "sts mach, %0\n\t"
             "sts macl, %1"
             : "=r" (*high), "=r" (*low), "+r" (p), "+r" (q)
             :
             : "mach", "macl", "memory");
#endif
}

/** @brief A dot product of rows in Q32 fits in a jo_fixed when its high word + 2^15 is under 2^16 (see jo_3d_row_product()) */
# define JO_3D_ROW_PRODUCT_HALF_RANGE       (0x8000u)
# define JO_3D_ROW_PRODUCT_RANGE_MASK       (0xFFFFu)
/** @brief Squared scales within this distance of 1 (Q16.16): the root and its inverse without the divider (see
 *  jo_3d_prepare_light()) */
# define JO_3D_NEAR_UNIT_SCALE              (256u)

/** @brief A dot product of 2 rows of a matrix in Q16.16 (64 bits by the MAC unit, >> 16, as the products of long long)
 *  @param a Row
 *  @param b Row
 *  @param value Output: the dot product (the squared length if a and b are the same row)
 *  @return false if it doesn't fit in a jo_fixed (then not a uniform scale, see jo_3d_prepare_light())
 */
static  __jo_force_inline bool              jo_3d_row_product(const jo_fixed * const a, const jo_fixed * const b, jo_fixed * const value)
{
    unsigned int                            high;
    unsigned int                            low;

    jo_3d_mac_dot(a, b, &high, &low);
    // (in a jo_fixed: the high word between -2^15 and 2^15 - 1; a squared length over JO_FIXED_MAX: not a uniform scale)
    if (high + JO_3D_ROW_PRODUCT_HALF_RANGE > JO_3D_ROW_PRODUCT_RANGE_MASK)
        return (false);
    *value = (jo_fixed)((high << 16) | (low >> 16));
    return (true);
}

/** @brief |x| <= tolerance (unsigned: no overflow)
 *  @param x Value (a signed value as unsigned)
 *  @param tolerance Tolerance (under 2^31)
 */
static  __jo_force_inline bool              jo_3d_is_within(const unsigned int x, const unsigned int tolerance)
{
    return (x + tolerance <= JO_MULT_BY_2(tolerance));
}

/** @brief Check if the rows of a matrix have the same length and are perpendicular (a rotation with a uniform scale)
 *  @param m Matrix
 *  @param first Output: the squared length of the first row (Q16.16)
 *  @remarks The squared lengths and the dot products of the rows in Q32 by the MAC unit, >> 16: each of them in a jo_fixed,
 *  s0 > 0, |s1 - s0|, |s2 - s0| and |dij| within s0 / 256
 */
static bool                                 jo_3d_rows_are_uniform(jo_fixed (* const m)[3], jo_fixed * const first)
{
    jo_fixed                                s[3];
    jo_fixed                                d[3];
    unsigned int                            tolerance;

    if (!(jo_3d_row_product(m[0], m[0], &s[0]) && s[0] > 0 &&
          jo_3d_row_product(m[1], m[1], &s[1]) && jo_3d_row_product(m[2], m[2], &s[2]) &&
          jo_3d_row_product(m[0], m[1], &d[0]) && jo_3d_row_product(m[0], m[2], &d[1]) &&
          jo_3d_row_product(m[1], m[2], &d[2])))
        return (false);
    *first = s[0];
    // (relative to the scale: 1/256 of |row 0|², the absolute tolerance of a scale of 1. A small flattened model (0.06,
    // 0.03, 0.06) passed as uniform, its normals were lit as the ones of a sphere)
    tolerance = JO_MAX((unsigned int)s[0] >> 8, 1u);
    return (jo_3d_is_within((unsigned int)(s[1] - s[0]), tolerance) &&
            jo_3d_is_within((unsigned int)(s[2] - s[0]), tolerance) &&
            jo_3d_is_within((unsigned int)d[0], tolerance) &&
            jo_3d_is_within((unsigned int)d[1], tolerance) &&
            jo_3d_is_within((unsigned int)d[2], tolerance));
}

/** @brief Check if a matrix is a rotation and a translation: its rows perpendicular, of a length near 1 */
static bool                                 jo_3d_matrix_is_rotation(jo_fixed (* const m)[3])
{
    jo_fixed                                first;

    return (jo_3d_rows_are_uniform(m, &first) && jo_3d_is_within((unsigned int)(first - JO_FIXED_1), JO_3D_NEAR_UNIT_SCALE));
}

/** @brief Prepare the lighting of an object
 *  @param context Output
 *  @remarks n' = M n, so n'.l = n.(M^T l): the light is transformed once in model space.
 *  @remarks When the matrix has a uniform scale s, |n'| = s |n| so there is no normalization per polygon.
 */
static __attribute__((noinline)) void       jo_3d_prepare_light(jo_3d_light_context *context, jo_fixed (* const matrix)[3])
{
    jo_fixed                                (*m)[3];
    jo_fixed                                s[3];
    long long                               c[3][3];
    long long                               biggest;
    jo_fixed                                scale;
    jo_fixed                                e;
    int                                     i;
    int                                     j;

    m = matrix;
    context->ready = true;
    context->columns_ready = false;
    // (a matrix known as a rotation: the squared length of its first row gives the same scale as below, the other rows are
    // not measured)
    if (context->rotation && jo_3d_row_product(m[0], m[0], &s[0]) && jo_3d_is_within((unsigned int)(s[0] - JO_FIXED_1), JO_3D_NEAR_UNIT_SCALE))
        context->uniform_scale = true;
    else
        context->uniform_scale = jo_3d_rows_are_uniform(m, &s[0]);
    if (!context->uniform_scale)
    {
        // A scale that is not uniform: a normal is transformed by the inverse of the transposed matrix, not by the matrix
        // (a slope of a model flattened 4 times was lit 12 levels off). The cofactors (rows 1 x 2, 2 x 0, 0 x 1): the same
        // directions, the length doesn't matter (normalized after), the sign of the determinant kept
        // (the products kept whole (Q32): shifted >> 16, the cofactors of a small model scaled by (0.003, 0.002, 0.003) were
        // all 0, its polygons were not lit; below 0.06 their directions were rounded)
        for (JO_ZERO(i); i < 3; ++i)
        {
            const jo_fixed *a = m[(i + 1) % 3];
            const jo_fixed *b = m[(i + 2) % 3];

            c[i][0] = (long long)a[1] * b[2] - (long long)a[2] * b[1];
            c[i][1] = (long long)a[2] * b[0] - (long long)a[0] * b[2];
            c[i][2] = (long long)a[0] * b[1] - (long long)a[1] * b[0];
        }
        // (in 32 bits: halved while too big, the directions don't change)
        for (biggest = 0, i = 0; i < 3; ++i)
            for (JO_ZERO(j); j < 3; ++j)
                biggest = JO_MAX(biggest, JO_ABS(c[i][j]));
        for (; biggest >= (1 << 24); biggest >>= 1)
            for (JO_ZERO(i); i < 3; ++i)
                for (JO_ZERO(j); j < 3; ++j)
                    c[i][j] >>= 1;
        // (after: the products of the 64 bits cofactors overflowed)
        if ((c[0][0] * m[0][0] + c[0][1] * m[0][1] + c[0][2] * m[0][2]) < 0)
            for (JO_ZERO(i); i < 3; ++i)
                for (JO_ZERO(j); j < 3; ++j)
                    c[i][j] = -c[i][j];
        // (the columns: n' = n.x c[0] + n.y c[1] + n.z c[2], like the rows of the matrix with jo_3d_transform_vector())
        for (JO_ZERO(i); i < 3; ++i)
            for (JO_ZERO(j); j < 3; ++j)
                context->columns[j][i] = (jo_fixed)c[i][j];
        context->columns_ready = true;
        return;
    }
    e = s[0] - JO_FIXED_1;
    if (jo_3d_is_within((unsigned int)e, JO_3D_NEAR_UNIT_SCALE))
    {
        // (a scale near 1, a rotation: the root of s0 and its inverse as jo_fixed_sqrt() and jo_fixed_div() give them,
        // without them: the root is 1 + ceil(e / 2) - 1 if e != 0, its inverse 2 - the root; exact for e in [-509, 514])
        scale = JO_FIXED_1 + ((e + 1) >> 1) - (e != 0);
        context->inverse_scale = JO_MULT_BY_2(JO_FIXED_1) - scale;
    }
    else
    {
        scale = jo_fixed_sqrt(s[0]);
        if (scale == 0)
        {
            context->uniform_scale = false;
            return;
        }
        context->inverse_scale = jo_fixed_div(JO_FIXED_1, scale);
    }
    context->light.x = jo_fixed_dot(m[0], (const jo_fixed *)context->direction);
    context->light.y = jo_fixed_dot(m[1], (const jo_fixed *)context->direction);
    context->light.z = jo_fixed_dot(m[2], (const jo_fixed *)context->direction);
}

/** @brief Prepare the lighting context of an object whose matrix is known as a rotation: only the light in model space
 *  (the same values as jo_3d_prepare_light(), which does any other matrix)
 *  @param context Lighting context (rotation set by the caller)
 */
static void                                 jo_3d_prepare_light_of_rotation(jo_3d_light_context * const context)
{
    jo_fixed                                (*m)[3];
    jo_fixed                                s;
    jo_fixed                                e;

    m = context->matrix;
    if (!context->rotation || !jo_3d_row_product(m[0], m[0], &s) || !jo_3d_is_within((unsigned int)(e = s - JO_FIXED_1), JO_3D_NEAR_UNIT_SCALE))
    {
        jo_3d_prepare_light(context, m);
        return;
    }
    context->ready = true;
    context->columns_ready = false;
    context->uniform_scale = true;
    context->inverse_scale = JO_FIXED_1 - ((e + 1) >> 1) + (e != 0);
    context->light.x = jo_fixed_dot(m[0], (const jo_fixed *)context->direction);
    context->light.y = jo_fixed_dot(m[1], (const jo_fixed *)context->direction);
    context->light.z = jo_fixed_dot(m[2], (const jo_fixed *)context->direction);
}

/** @brief Lighting: minimum length of a normal that is not normalized for the uniform scale path (see jo_3d_light_intensity_generic()): 1/16 (Q16.16) */
# define JO_3D_LIGHT_MIN_NORMAL_LENGTH      (4096)

/** @brief Brightness of a polygon when the matrix has no uniform scale or the normal is not a unit vector
 *  @param context Lighting context of the object
 *  @param normal Normal of the polygon (model space)
 *  @return Cosine between the view space normal and the light direction (Q16.16)
 *  @remarks Not inlined: the fast path of jo_3d_apply_light() needs no stack
 *  @remarks Uniform scale: (n . l) / (scale |n|), a square root and a division (the normals of the models exported by Jo
 *           Map Editor are not unit vectors: 117 of the 192 normals of a rock model). The same result as
 *           the normal transformed and normalized within 0.0006 (0.0025 for the normal transformed), measured on PC. The very
 *           short or very long normals are transformed and normalized
 */
static __attribute__((noinline)) jo_fixed   jo_3d_light_intensity_generic(jo_3d_light_context * const context, const jo_pos3D_fixed * const normal)
{
    jo_pos3D_fixed                          n;
    long long                               len2;
    jo_fixed                                len;

    if (context->uniform_scale)
    {
        len2 = jo_3d_squared_length(normal);
        if (len2 > 0 && len2 <= JO_FIXED_MAX && (len = jo_fixed_sqrt((jo_fixed)len2)) >= JO_3D_LIGHT_MIN_NORMAL_LENGTH)
            return (jo_fixed_div(jo_fixed_mult(jo_fixed_dot((const jo_fixed *)normal, (const jo_fixed *)&context->light),
                                               context->inverse_scale), len));
    }
    if (!context->columns_ready)
    {
        jo_3d_get_columns(context->matrix, context->columns);
        context->columns_ready = true;
    }
    jo_3d_transform_vector(context->columns, (const jo_fixed *)normal, (jo_fixed *)&n);
    jo_3d_normalize(&n);
    return (jo_fixed_dot((const jo_fixed *)&n, (const jo_fixed *)context->direction));
}

/** @brief Check if a normal is a unit vector: |(|n|² >> 16) - 1| <= JO_3D_UNIFORM_SCALE_TOLERANCE (Q16.16)
 *  @param normal Normal
 *  @return true if it is
 *  @remarks |n|² summed on 64 bits by the MAC unit: |n|² in [(1 - t) << 16, ((1 + t) << 16) + 0xFFFF], so
 *           |n|² + 2^24 - 2^32 in [0, 0x0201FFFF] (t = 0x100). Same result as jo_3d_squared_length()
 */
static  __jo_force_inline bool              jo_3d_is_unit_normal(const jo_pos3D_fixed * const normal)
{
    unsigned int                            high;
    unsigned int                            low;

    jo_3d_mac_dot((const jo_fixed *)normal, (const jo_fixed *)normal, &high, &low);
    low += 0x01000000u;
    high += low < 0x01000000u;
    return (high == 1 && low <= 0x0201FFFFu);
}

/** @brief Color component lit: jo_3d_light_clamp[component + level] = component + level - 16, between 0 and 31 (one more
 *  level for the fog, see jo_3d_apply_fog()) */
static const unsigned char                  jo_3d_light_clamp[JO_3D_RGB_COMPONENT_MASK + JO_3D_LIGHT_MAX_LEVEL + 2] =
{
     0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,
     0,  1,  2,  3,  4,  5,  6,  7,  8,  9, 10, 11, 12, 13, 14, 15,
    16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31,
    31, 31, 31, 31, 31, 31, 31, 31, 31, 31, 31, 31, 31, 31, 31, 31
};

/** @brief Shades of the palette lighting (see jo_3d_set_palette_light()): 0 = off */
static int                                  __jo_3d_palette_light_levels = 0;
/** @brief Color codes between 2 shades of a color (see jo_3d_set_palette_light()) */
static int                                  __jo_3d_palette_light_stride = 0;

#ifdef JO_COMPILE_WITH_3D_CEL_SHADING_SUPPORT

/** @brief Levels of the light (0 to JO_3D_LIGHT_MAX_LEVEL): the level of each band (see jo_3d_set_light_bands()), the
 *  identity without bands. Read by jo_3d_apply_light() and the assembly polygon loop (jo_3d_polygon_loop.light_bands) */
static unsigned char                        __jo_3d_light_bands[JO_3D_LIGHT_MAX_LEVEL + 1];
/** @brief The levels of the bands are this many times nearer to the neutral level than the middle of their band */
# define JO_3D_LIGHT_BAND_SOFTNESS          (2)
static bool                                 __jo_3d_light_bands_ready = false;

void                                        jo_3d_set_light_bands(const int count)
{
    register int                            level;
    int                                     band;
    int                                     middle;

    for (JO_ZERO(level); level <= JO_3D_LIGHT_MAX_LEVEL; ++level)
    {
        if (count < 2 || count > JO_3D_LIGHT_MAX_LEVEL + 1)
        {
            __jo_3d_light_bands[level] = (unsigned char)level;
            continue;
        }
        // (the band of the level, then the middle of the band, half as far from the neutral level: the bands of the
        // ends were black and white; computed once, the divisions don't matter)
        band = level * count / (JO_3D_LIGHT_MAX_LEVEL + 1);
        middle = (JO_MULT_BY_2(band) + 1) * (JO_3D_LIGHT_MAX_LEVEL + 1) / JO_MULT_BY_2(count);
        __jo_3d_light_bands[level] = (unsigned char)(JO_3D_LIGHT_NEUTRAL_LEVEL + (middle - JO_3D_LIGHT_NEUTRAL_LEVEL) / JO_3D_LIGHT_BAND_SOFTNESS);
    }
    __jo_3d_light_bands_ready = true;
}

/** @brief The table of the bands (the identity until jo_3d_set_light_bands() is called) */
static  __jo_force_inline const unsigned char *jo_3d_light_bands(void)
{
    if (!__jo_3d_light_bands_ready)
        jo_3d_set_light_bands(0);
    return (__jo_3d_light_bands);
}

#endif /* JO_COMPILE_WITH_3D_CEL_SHADING_SUPPORT */

void                                        jo_3d_set_palette_light(const int levels, const int stride)
{
    __jo_3d_palette_light_levels = levels > 0 && levels <= JO_3D_LIGHT_MAX_LEVEL + 1 ? levels : 0;
    __jo_3d_palette_light_stride = stride;
}

#ifdef JO_COMPILE_WITH_3D_CEL_SHADING_SUPPORT
/** @brief The level of its band (see jo_3d_set_light_bands()) */
# define JO_3D_LIGHT_BAND(LEVEL)            ((LEVEL) = jo_3d_light_bands()[(LEVEL)])
#else
# define JO_3D_LIGHT_BAND(LEVEL)            ((void)0)
#endif

/** @brief Level of the light of a cosine (0 to JO_3D_LIGHT_MAX_LEVEL, JO_3D_LIGHT_NEUTRAL_LEVEL: the color unchanged): a
 *  macro, the same code in jo_3d_apply_light() as before the light at the vertices (jo_3d_apply_smooth_light())
 *  @param D Cosine between the normal and the light direction (Q16.16, a variable: clamped, its sign changed)
 *  @param ATTRIBUTE Polygon attribute (a textured polygon is lit on both sides)
 *  @param LEVEL Variable of the level (the level of its band with the cel shading)
 */
# define JO_3D_LIGHT_LEVEL(D, ATTRIBUTE, LEVEL) \
    do \
    { \
        /* Facing the light: brighter (up to +15), facing away: darker (down to -16) */ \
        if ((D) > JO_FIXED_1) \
            (D) = JO_FIXED_1; \
        else if ((D) < -JO_FIXED_1) \
            (D) = -JO_FIXED_1; \
        /* Textured polygons are lit on both sides */ \
        if (((ATTRIBUTE)->sort & JO_3D_USE_TEXTURE) && (D) > 0) \
            (D) = -(D); \
        /* D in [-1, 1]: (-16 D +/- 1) >> 16 in [-16, 15], so LEVEL in [0, JO_3D_LIGHT_MAX_LEVEL] */ \
        (LEVEL) = JO_3D_LIGHT_NEUTRAL_LEVEL; \
        if (D) \
            (LEVEL) += (-JO_MULT_BY_16(D) + ((D) > 0 ? 1 : -1)) >> 16; \
        JO_3D_LIGHT_BAND(LEVEL); \
    } while (0)

/** @brief Apply a uniform light level to the original RGB color, clamping each channel. */
static __jo_force_inline jo_color           jo_3d_lit_rgb(const int color, const int level)
{
    const unsigned char * const             clamp = jo_3d_light_clamp + level;

    return ((color & JO_COLOR_SATURN_MSB) |
            ((int)clamp[JO_COLOR_SATURN_GET_B(color)] << 10) |
            ((int)clamp[JO_COLOR_SATURN_GET_G(color)] << 5) |
            clamp[JO_COLOR_SATURN_GET_R(color)]);
}

/** @brief Apply the lighting to a VDP1 command
 *  @param cmd VDP1 command
 *  @param context Lighting context of the object
 *  @param polygon Polygon
 *  @param attribute Polygon attribute
 *  @remarks Fast path (uniform scale, unit normal): cosine = (n . l) / scale, l = the light in model space (see jo_3d_prepare_light())
 */
static  __jo_force_inline void              jo_3d_apply_light(jo_vdp1_command *cmd, jo_3d_light_context *context,
                                                              const jo_3d_polygon * const polygon, const jo_3d_polygon_attribute * const attribute)
{
    jo_fixed                                d;
    int                                     level;
    int                                     mode;

    if (!context->ready)
        jo_3d_prepare_light(context, context->matrix);
    if (context->uniform_scale && jo_3d_is_unit_normal(&polygon->normal))
        d = jo_fixed_mult(jo_fixed_dot((const jo_fixed *)&polygon->normal, (const jo_fixed *)&context->light), context->inverse_scale);
    else
        d = jo_3d_light_intensity_generic(context, &polygon->normal);
    JO_3D_LIGHT_LEVEL(d, attribute, level);
    if (__jo_3d_palette_light_levels && (attribute->sort & JO_3D_USE_TEXTURE ?
        (attribute->draw_mode & JO_VDP1_COLOR_MODE_MASK) == JO_VDP1_COLOR_MODE_16_BANK : !(attribute->color & JO_COLOR_SATURN_MSB)))
    {
        cmd->colr = (unsigned short)(attribute->color + ((level * __jo_3d_palette_light_levels) >> 5) * __jo_3d_palette_light_stride);
        return;
    }
    if (attribute->sort & JO_3D_USE_TEXTURE)
    {
        // Gouraud shading with the same brightness for the 4 vertices (RGB frame buffer only)
        if (__jo_screen.hires)
            return;
        // Gouraud with half transparency (7) or half luminance (6) kept, the shadow (1) is not lit (1 + gouraud is
        // prohibited)
        mode = cmd->pmod & JO_VDP1_COLOR_CALC_MASK;
        if (mode == 1)
            return;
        // (the half transparency or luminance of a gouraud polygon too: 7 and 6 became 4)
        mode &= 3;
        cmd->pmod = (cmd->pmod & ~JO_VDP1_COLOR_CALC_MASK) | JO_VDP1_COLOR_CALC_GOURAUD | (mode == 2 || mode == 3 ? mode : 0);
        cmd->grda = JO_DIV_BY_8(JO_VDP1_LIGHT_TABLE_OFFSET) + level;
        return;
    }
    // A palette color without the palette lighting (jo_3d_set_palette_light()): not lit (its index is not a RGB color)
    if (!(attribute->color & JO_COLOR_SATURN_MSB))
        return;
    // Untextured polygon: change the color itself (each component + level - 16, between 0 and 31)
    cmd->colr = jo_3d_lit_rgb(attribute->color, level);
}

/** @brief Check if a polygon is lit by jo_3d_apply_light() (the light changes its color or its gouraud table)
 *  @param attribute Polygon attribute
 *  @return true if it is lit
 */
static  __jo_force_inline bool              jo_3d_is_lit(const jo_3d_polygon_attribute * const attribute)
{
    return ((attribute->sort & JO_3D_USE_LIGHT) && !(attribute->sort & JO_3D_USE_PALETTE) &&
            ((attribute->draw_mode & JO_VDP1_COLOR_MODE_MASK) == JO_VDP1_COLOR_MODE_RGB ||
             (attribute->draw_mode & JO_VDP1_COLOR_MODE_MASK) == JO_VDP1_COLOR_MODE_16_LOOKUP ||
             (__jo_3d_palette_light_levels && (attribute->draw_mode & JO_VDP1_COLOR_MODE_MASK) == JO_VDP1_COLOR_MODE_16_BANK)));
}

/** @brief Outcode of a vertex: position against the screen, the guard band and the near plane
 *  @param x Screen position
 *  @param y Screen position
 *  @param right Right of the screen (system clipping)
 *  @param bottom Bottom of the screen (system clipping)
 *  @param guard Guard band (pixels, see jo_3d_set_guard_band())
 *  @return JO_3D_CODE_xxx flags
 */
static  __jo_force_inline unsigned int      jo_3d_screen_code(const int x, const int y, const int right, const int bottom, const int guard)
{
    unsigned int                            code;

    JO_ZERO(code);
    // One unsigned comparison for each axis when the vertex is on the screen (most common case)
    if ((unsigned int)x > (unsigned int)right)
    {
        if (x < 0)
            code = x < -guard ? JO_3D_CODE_LEFT | JO_3D_CODE_GUARD : JO_3D_CODE_LEFT;
        else
            code = x > right + guard ? JO_3D_CODE_RIGHT | JO_3D_CODE_GUARD : JO_3D_CODE_RIGHT;
    }
    if ((unsigned int)y > (unsigned int)bottom)
    {
        if (y < 0)
            code |= y < -guard ? JO_3D_CODE_TOP | JO_3D_CODE_GUARD : JO_3D_CODE_TOP;
        else
            code |= y > bottom + guard ? JO_3D_CODE_BOTTOM | JO_3D_CODE_GUARD : JO_3D_CODE_BOTTOM;
    }
    return (code);
}

/** @brief Guard band of the textured polygons (see jo_3d_set_guard_band()): they are cut at the edges of the screen only
 *  beyond the biggest guard band. Cut there, each part gets its exact piece of the texture: it costs much more CPU time than
 *  the VDP1 spends on the pixels outside of the screen (a guard band of 64 pixels: 43 ms of a CPU for the trunk of a tree next
 *  to the camera, 25 ms with this one, 1 ms more of the VDP1). Fewer parts (see jo_3d_set_fewer_parts()): the guard band
 *  set, the VDP1 is the limit there
 *  @param ctx The CPU that draws
 */
static  __jo_force_inline int               jo_3d_texture_guard_band(const jo_3d_cpu_context * const ctx)
{
    return (*(volatile bool *)JO_CACHE_THROUGH(&__jo_3d_fewer_parts) ? *ctx->guard_band : JO_3D_MAX_GUARD_BAND);
}

/** @brief Outcode of a vertex of a textured polygon: JO_3D_CODE_GUARD with the guard band of the textured polygons (see
 *  jo_3d_texture_guard_band()); a vertex behind the near plane or very far outside keeps its code
 */
static  __jo_force_inline unsigned int      jo_3d_texture_code(const jo_3d_vertex * const v, const int right, const int bottom, const int guard)
{
    unsigned int                            code;

    code = (unsigned int)v->zc & JO_3D_CODE_MASK;
    if ((code & (JO_3D_CODE_GUARD | JO_3D_CODE_NEAR | JO_3D_CODE_VIEW)) != JO_3D_CODE_GUARD)
        return (code);
    return ((code & ~(unsigned int)JO_3D_CODE_GUARD) |
            (jo_3d_screen_code(JO_3D_VERTEX_X(v), JO_3D_VERTEX_Y(v), right, bottom, guard) & JO_3D_CODE_GUARD));
}

/** @brief A copy of a vertex of a textured polygon with its outcode of the guard band of the textured polygons (see
 *  jo_3d_texture_code())
 */
static  __jo_force_inline void              jo_3d_copy_texture_vertex(jo_3d_vertex * const out, const jo_3d_vertex * const in, const int right,
                                                                      const int bottom, const int guard)
{
    *out = *in;
    out->zc = (in->zc & ~(jo_fixed)JO_3D_CODE_MASK) | (jo_fixed)jo_3d_texture_code(in, right, bottom, guard);
}

/** @brief Check if a vertex is very far outside of the screen: |x| or |y| > z * 2^JO_3D_FAR_OUTSIDE_SHIFT (its projection could overflow)
 *  @remarks When z >= 2^(31 - JO_3D_FAR_OUTSIDE_SHIFT - 1), x and y (32767 units at most) can't be so far
 */
static  __jo_force_inline bool              jo_3d_is_far_outside(const jo_fixed x, const jo_fixed y, const jo_fixed z)
{
    unsigned int                            limit;

    if (z >= (1 << (31 - JO_3D_FAR_OUTSIDE_SHIFT - 1)))
        return (false);
    limit = (unsigned int)z << JO_3D_FAR_OUTSIDE_SHIFT;
    // |x| > limit <=> x + limit is not in [0, 2 * limit]
    return ((unsigned int)(x + limit) > JO_MULT_BY_2(limit) || (unsigned int)(y + limit) > JO_MULT_BY_2(limit));
}

/** @brief The sides of the view volume a point of the view space is outside of (the planes through the camera and the edges
 *  of the screen: JO_3D_CODE_LEFT...), behind the near plane or very far outside of the screen
 *  @param pd Projection distance (pixels, Q16.16)
 *  @remarks 64 bits products: in 32 bits (x x pixels, z x pixels) they overflowed at 186 units from the camera (a long
 *  wall next to the camera: its vertices behind it got wrong sides, the polygon was rejected, a piece of it missing)
 */
static  __jo_force_inline unsigned int      jo_3d_side_code(const jo_fixed x, const jo_fixed y, const jo_fixed z, const int cx,
                                                            const int cy, const int right, const int bottom, const jo_fixed pd)
{
    long long                               px;
    long long                               py;
    unsigned int                            code;

    px = (long long)x * pd;
    py = (long long)y * pd;
    // (z x 65536 x pixels: one 32 x 32 bits product each, the pixels x 65536 fit in 32 bits)
    JO_ZERO(code);
    if (px + (long long)z * JO_MULT_BY_65536(cx) < 0)
        code |= JO_3D_CODE_LEFT;
    if ((long long)z * JO_MULT_BY_65536(right - cx) - px < 0)
        code |= JO_3D_CODE_RIGHT;
    if (py + (long long)z * JO_MULT_BY_65536(cy) < 0)
        code |= JO_3D_CODE_TOP;
    if ((long long)z * JO_MULT_BY_65536(bottom - cy) - py < 0)
        code |= JO_3D_CODE_BOTTOM;
    return (code);
}

/*
** Transformation of the vertices by the SCU DSP (see jo_3d_enable_dsp()): the DSP computes the 3 x 3 part of the matrix
** for a batch of vertices while the CPU projects the previous batch with the assembly loop (__jo_3d_project_loop(): it adds
** the translation). The DSP reads the vertices in the high work RAM by DMA and writes the results in 2 buffers of the
** high work RAM, used in turn.
** The results are the same as the CPU (48 bits products, bits 47 to 16 kept).
*/

/** @brief Vertices of a batch of the DSP (bank 1: 3 words per vertex, 63 words at most) */
# define JO_3D_DSP_BATCH                    (21)
/** @brief Data RAM words of the parameters of a batch (bank 0, see jo_engine/dsp/xform.dsp) */
# define JO_3D_DSP_PARAMS                   (60)
/** @brief Vertex count under which the CPU transforms the vertices (the DSP has an overhead) */
# define JO_3D_DSP_MIN_VERTICES             (12)
/** @brief CPU using the DSP: -1 none, 0 master CPU, 1 slave CPU */
static int                                  __jo_3d_dsp_cpu = -1;
/** @brief Words of a buffer of results: a multiple of the cache line (each buffer starts on a line: its lines are purged
 *  from its start, see jo_3d_transform_vertices_dsp(). With 63 words, the buffer 1 started 4 bytes before a line: the
 *  purge missed its last line and old results were projected, a far vertex of a terrain for example) */
# define JO_3D_DSP_RESULT_WORDS             (((JO_3D_DSP_BATCH * 3 * sizeof(jo_fixed) + JO_SH2_CACHE_LINE_SIZE - 1) & ~(JO_SH2_CACHE_LINE_SIZE - 1)) / sizeof(jo_fixed))
static jo_fixed                             __jo_3d_dsp_results[2][JO_3D_DSP_RESULT_WORDS] __attribute__((aligned(16))) JO_WORK_RAM_ENGINE_WORK_SECTION;

void                                        jo_3d_enable_dsp(const bool slave_cpu)
{
    unsigned int                            table[2 * JO_3D_DSP_BATCH];
    register unsigned int                   i;

    jo_dsp_load_program(dsp_xform, sizeof(dsp_xform) / sizeof(*dsp_xform));
    // Bank 2: first word of each vertex in the bank 1, twice (see jo_engine/dsp/xform.dsp)
    for (JO_ZERO(i); i < JO_3D_DSP_BATCH; ++i)
        table[2 * i] = table[2 * i + 1] = 3 * i;
    jo_dsp_write_data(2, 0, table, 2 * JO_3D_DSP_BATCH);
    __jo_3d_dsp_cpu = slave_cpu ? 1 : 0;
    __jo_vdp1_view_changed = true;
}

void                                        jo_3d_disable_dsp(void)
{
    __jo_3d_dsp_cpu = -1;
    __jo_vdp1_view_changed = true;
}

/** @brief Start the transformation of a batch of vertices by the DSP
 *  @param in Vertices (high work RAM)
 *  @param out Results
 *  @param count Vertex count (JO_3D_DSP_BATCH at most)
 */
static  __jo_force_inline void              jo_3d_dsp_start_batch(const jo_pos3D_fixed * const in, jo_fixed * const out, const unsigned int count)
{
    unsigned int                            params[4];

    params[0] = ((unsigned int)in & ~JO_CACHE_THROUGH(0)) >> 2;
    params[1] = ((unsigned int)out & ~JO_CACHE_THROUGH(0)) >> 2;
    params[2] = count - 1;
    params[3] = 3 * count;
    jo_dsp_write_data(0, JO_3D_DSP_PARAMS, params, 4);
    jo_dsp_start(0);
}

/** @brief Check if the DSP can read an address (high work RAM, cached or cache-through)
 *  @param ptr Address
 *  @return true if the DSP can read it by DMA
 */
static  __jo_force_inline bool              jo_3d_dsp_can_read(const void * const ptr)
{
    return ((((unsigned int)ptr) & 0xDFF00000) == JO_WORK_RAM_HIGH);
}

/*
** Transformation and projection of the vertices in assembly (the common path: a vertex in front of the near plane and
** not very far outside of the screen).
**
** Registers of the loop: r8 input vertex, r9 output vertex, r10 columns of the matrix, r14 parameters,
** r11/r12 view space x/y of the pending vertex (its division runs), r13 pending output vertex, r7 division unit.
** The pending vertex is finished after the multiplications of the next vertex (the division unit needs 39 cycles).
** A vertex of the slow path (near or far outside) is projected by __jo_3d_project_slow() and the pending vertex
** becomes a scratch vertex of the stack frame (the stale quotient is written there).
*/

/** @brief Parameters of __jo_3d_transform_loop() (the offsets are used by the assembly) */
typedef struct
{
    jo_fixed                                tx;         // 0: translation
    jo_fixed                                ty;         // 4
    jo_fixed                                tz;         // 8
    jo_fixed                                near_z;     // 12
    jo_fixed                                pd_high;    // 16: projection distance << 16, as a 64 bits dividend
    jo_fixed                                pd_low;     // 20
    int                                     cx;         // 24
    int                                     cy;         // 28
    int                                     right;      // 32
    int                                     bottom;     // 36
    int                                     guard;      // 40
    const jo_pos3D_fixed                    *end;       // 44: end of the input vertices
    int                                     far;        // 48: screen position beyond which a vertex is very far outside
    int                                     right_guard;// 52: right + guard
    int                                     bottom_guard;// 56: bottom + guard
    int                                     view_delta; // 60: bytes from a vertex to its view space position
    jo_fixed                                pd;         // projection distance (the slow path)
}                                           jo_3d_transform_params;

/** @brief Project a vertex behind the near plane
 *  @param k Parameters
 *  @param v Vertex (output)
 *  @param x View space position
 *  @param y View space position
 *  @param z View space depth
 *  @remarks Called by the assembly loop: not static (not inlined, kept by the link time optimization)
 */
void __attribute__((noinline, used, externally_visible)) __jo_3d_project_slow(const jo_3d_transform_params * const k, jo_3d_vertex * const v,
                                                                 const jo_fixed x, const jo_fixed y, const jo_fixed z)
{
    jo_3d_view_position                     *view;

    view = (jo_3d_view_position *)((char *)v + k->view_delta);
    view->x = x;
    view->y = y;
    jo_3d_set_vertex(v, 0, 0, z, JO_3D_CODE_NEAR | JO_3D_CODE_VIEW | jo_3d_side_code(x, y, z, k->cx, k->cy, k->right, k->bottom, k->pd));
}

/** @brief Transform and project the vertices (assembly, see above)
 *  @param columns Columns of the matrix (see jo_3d_get_columns())
 *  @param in Vertices (model space)
 *  @param out Vertices (output)
 *  @param k Parameters (k->end: end of the input vertices, at least one vertex)
 */
extern void                                 __jo_3d_transform_loop(const jo_fixed columns[9], const jo_pos3D_fixed *in, jo_3d_vertex *out,
                                                                   const jo_3d_transform_params * const k);

#ifdef JO_PC
# define JO_PC_3D_TRANSFORM
# include "pc/pc_3d_loops.h"
# undef JO_PC_3D_TRANSFORM
#else
/* FINISH: project the pending vertex (r11, r12, r7: view space x, y and z, r13: output): the quotient of the division
   unit, the screen position, its outcode (JO_3D_CODE_LEFT 1, RIGHT 2, TOP 4, BOTTOM 8, GUARD 16, see jo_3d_screen_code()),
   then the packed vertex (very far outside of the screen: the view space position in the parallel array, VIEW 64) */
__asm__(
"    .macro SCREEN_CODE\n"
"    mov.l @(32, r14), r6\n"             /* right */
"    mov #0, r0\n"
"    cmp/hi r6, r4\n"                    /* outside horizontally (x < 0 or x > right) */
"    bf 1f\n"
"    mov.l @(40, r14), r6\n"             /* guard band */
"    cmp/pz r4\n"
"    bf 2f\n"
"    mov.l @(52, r14), r0\n"
"    cmp/gt r0, r4\n"                    /* x > right + guard: outside of the guard band */
"    movt r0\n"
"    shll2 r0\n"
"    shll2 r0\n"
"    bra 1f\n"
"    or #2, r0\n"
"2:  neg r6, r6\n"
"    cmp/gt r4, r6\n"                    /* x < -guard */
"    movt r0\n"
"    shll2 r0\n"
"    shll2 r0\n"
"    or #1, r0\n"
"1:  mov.l @(36, r14), r6\n"             /* bottom */
"    cmp/hi r6, r5\n"
"    bf 3f\n"
"    mov.l @(40, r14), r6\n"
"    cmp/pz r5\n"
"    bf 4f\n"
"    mov.l @(56, r14), r6\n"
"    cmp/gt r6, r5\n"                    /* y > bottom + guard */
"    movt r6\n"
"    shll2 r6\n"
"    shll2 r6\n"
"    or r6, r0\n"
"    bra 3f\n"
"    or #8, r0\n"
"4:  neg r6, r6\n"
"    cmp/gt r5, r6\n"
"    movt r6\n"
"    shll2 r6\n"
"    shll2 r6\n"
"    or r6, r0\n"
"    or #4, r0\n"
"3:  tst #16, r0\n"                     /* outside of the guard band: maybe very far (|x| or |y| > the far limit) */
"    bt 11f\n"
"    mov.l @(48, r14), r6\n"             /* far limit */
"    cmp/gt r6, r4\n"
"    bt 13f\n"
"    neg r6, r6\n"
"    cmp/gt r4, r6\n"
"    bt 13f\n"
"    neg r6, r6\n"
"    cmp/gt r6, r5\n"
"    bt 13f\n"
"    neg r6, r6\n"
"    cmp/gt r5, r6\n"
"    bf 11f\n"
"13: mov.l @(60, r14), r6\n"             /* very far outside: the view space position in the parallel array */
"    add r13, r6\n"
"    mov.l r11, @r6\n"
"    mov.l r12, @(4, r6)\n"
"    or #64, r0\n"
"11:\n"
"    .endm\n"
"    .macro FINISH\n"
"    mov.l 7f, r6\n"                     /* division unit */
"    mov.l @(28, r14), r5\n"             /* cy */
"    mov.l @(20, r6), r0\n"              /* DVDNTL: the quotient */
"    dmuls.l r11, r0\n"
"    mov.l @(24, r14), r6\n"             /* cx */
"    sts mach, r4\n"
"    dmuls.l r12, r0\n"
"    add r6, r4\n"
"    sts mach, r0\n"
"    add r0, r5\n"
"    SCREEN_CODE\n"
"    shll16 r4\n"                        /* the packed vertex */
"    extu.w r5, r5\n"
"    or r5, r4\n"
"    mov.l r4, @r13\n"
"    mov #-128, r6\n"
"    and r6, r7\n"
"    or r0, r7\n"
"    mov.l r7, @(4, r13)\n"
"    .endm\n"
"    .macro MAKE_VERTEX\n"
     /* x, y, z: the vertex rotated by the DSP, or that needs no rotation */
"    mov.l @r8+, r1\n"
"    mov.l @r8+, r2\n"
"    mov.l @r8+, r3\n"
     /* r4 and r5 are free until FINISH. Separate each translation load from its use. */
"    mov.l @(0, r14), r0\n"
"    mov.l @(4, r14), r4\n"
"    mov.l @(8, r14), r5\n"
"    add r0, r1\n"
"    add r4, r2\n"
"    add r5, r3\n"
"    .endm\n"
"    .text\n"
"    .align 2\n"
"    .global ___jo_3d_project_loop\n"
"___jo_3d_project_loop:\n"
"    mov.l r8, @-r15\n"
"    mov.l r9, @-r15\n"
"    mov.l r10, @-r15\n"
"    mov.l r11, @-r15\n"
"    mov.l r12, @-r15\n"
"    mov.l r13, @-r15\n"
"    mov.l r14, @-r15\n"
"    sts.l pr, @-r15\n"
"    add #-16, r15\n"                    /* scratch vertex and view position */
"    mov #0, r10\n"                     /* no previous projected depth */
"    mov r5, r8\n"
"    mov r6, r9\n"
"    mov r7, r14\n"
     /* There is no pending projection before the first vertex. */
"    MAKE_VERTEX\n"
"    bra 17f\n"
"    mov #0, r7\n"
"5:\n"
"    MAKE_VERTEX\n"
"    FINISH\n"
"17:\n"
     /* behind the near plane: the slow path */
"    mov.l @(12, r14), r0\n"
"    cmp/ge r3, r0\n"
"    bt 8f\n"
"    cmp/eq r3, r10\n"                  /* the quotient is still valid at the same depth */
"    bt 14f\n"
"    mov r3, r10\n"
     /* k = pd / z in the background: the vertex is pending */
"    mov.l 7f, r6\n"
"    mov.l @(16, r14), r0\n"
"    mov.l r3, @(0, r6)\n"               /* DVSR */
"    mov.l @(20, r14), r4\n"
"    mov.l r0, @(16, r6)\n"              /* DVDNTH */
"    mov.l r4, @(20, r6)\n"              /* DVDNTL: starts the division */
"14:\n"
"    mov r1, r11\n"
"    mov r2, r12\n"
"    mov r3, r7\n"
"    mov r9, r13\n"
"9:\n"
"    mov.l @(44, r14), r0\n"
"    add #8, r9\n"
"    cmp/hs r0, r8\n"
"    bf 5b\n"
     /* the last pending vertex */
"    FINISH\n"
"    add #16, r15\n"
"    lds.l @r15+, pr\n"
"    mov.l @r15+, r14\n"
"    mov.l @r15+, r13\n"
"    mov.l @r15+, r12\n"
"    mov.l @r15+, r11\n"
"    mov.l @r15+, r10\n"
"    mov.l @r15+, r9\n"
"    rts\n"
"    mov.l @r15+, r8\n"
"8:\n"
     /* slow path: __jo_3d_project_slow(k, v, x, y, z), then the scratch vertex is pending */
"    mov r14, r4\n"
"    mov r9, r5\n"
"    mov r1, r6\n"
"    mov r2, r7\n"
"    mov.l 10f, r0\n"
"    jsr @r0\n"
"    mov.l r3, @-r15\n"
"    add #4, r15\n"
"    mov #0, r10\n"                     /* a slow vertex breaks the run of projected depths */
     /* (the scratch vertex is finished with the view space x and y of the vertex before: if it was very far outside, its
        view space position was written at the scratch vertex + view_delta, under the stack (the blocks of jo_malloc()
        there were broken). 0, 0: the center of the screen, never very far) */
"    mov #0, r11\n"
"    mov #0, r12\n"
"    bra 9b\n"
"    mov r15, r13\n"
"    .align 2\n"
"7:  .long 0xFFFFFF00\n"
"10: .long ___jo_3d_project_slow\n"
);

/*
** The same with the rotation: x, y, z = columns . vertex (mac.l, bits 47 to 16 of the 64 bits sums).
**
** On a console a mac.l keeps the multiplier for 4 cycles and the program waits for its sum: the instructions on the
** registers put after each mac.l are free. They pack and write the vertex before the pending one, and add the
** translation. So 3 vertices are in the loop: r8 is transformed, the division of r11/r12/r7 (view space x, y, z; output
** r13) runs, and r4/r5/r6 (screen x, y, second word; output r0) wait to be written.
** The first vertex and the vertex after one of the slow path have nothing before them: 0, 0 is projected (the center of the
** screen) and written in the scratch vertex of the stack frame.
*/
__asm__(
"    .macro WRITE_VERTEX to\n"
"    shll16 r4\n"
"    extu.w r5, r5\n"
"    or r5, r4\n"
"    mov.l r4, @\\to\n"
"    mov.l r6, @(4, \\to)\n"
"    .endm\n"
     /* r4, r5: the screen position of the pending vertex, from cx in r6, cy in r5 and its first product; r6: its second
        word when it is on the screen. outside: called for the others */
"    .macro SCREEN_POSITION outside\n"
"    sts mach, r4\n"
"    dmuls.l r12, r0\n"
"    add r6, r4\n"
"    mov.l @(32, r14), r6\n"             /* right */
"    nop\n"
"    sts mach, r0\n"
"    cmp/hi r6, r4\n"                    /* x < 0 or x > right */
"    add r0, r5\n"
"    mov.l @(36, r14), r6\n"             /* bottom */
"    bt \\outside\n"
"    cmp/hi r6, r5\n"
"    bt \\outside\n"
"    mov r7, r6\n"
"    .endm\n"
"    .pushsection .text.jo_hot.06,\"ax\",@progbits\n"
"    .align 4\n"
"    .global ___jo_3d_transform_loop\n"
"___jo_3d_transform_loop:\n"
"    mov.l r8, @-r15\n"
"    mov.l r9, @-r15\n"
"    mov.l r10, @-r15\n"
"    mov.l r11, @-r15\n"
"    mov.l r12, @-r15\n"
"    mov.l r13, @-r15\n"
"    mov.l r14, @-r15\n"
"    sts.l pr, @-r15\n"
"    add #-16, r15\n"                    /* scratch vertex */
"    mov r4, r10\n"
"    mov r5, r8\n"
"    mov r6, r9\n"
"    mov r7, r14\n"
"    mov #0, r11\n"
"    mov #0, r12\n"
"    mov r15, r13\n"
"    mov r15, r0\n"
"    .align 2\n"
"5:  clrmac\n"
"    mac.l @r8+, @r10+\n"
"    shll16 r4\n"
"    extu.w r5, r5\n"
"    mac.l @r8+, @r10+\n"
"    or r5, r4\n"
"    mov.l r4, @r0\n"
"    mac.l @r8+, @r10+\n"
"    mov.l r6, @(4, r0)\n"
"    add #-12, r8\n"
"    mov.l @(0, r14), r5\n"
"    sts mach, r4\n"
"    sts macl, r1\n"
"    clrmac\n"
"    mac.l @r8+, @r10+\n"
"    xtrct r4, r1\n"
"    add r5, r1\n"                       /* x */
"    mac.l @r8+, @r10+\n"
"    mov.l @(4, r14), r5\n"
"    mov #-128, r0\n"
"    mac.l @r8+, @r10+\n"
"    add #-12, r8\n"
"    and r0, r7\n"                       /* the depth of the pending vertex without its outcode */
"    mov.l 7f, r6\n"                     /* division unit */
"    sts mach, r4\n"
"    sts macl, r2\n"
"    clrmac\n"
"    mac.l @r8+, @r10+\n"
"    xtrct r4, r2\n"
"    add r5, r2\n"                       /* y */
"    mac.l @r8+, @r10+\n"
"    mov.l @(8, r14), r5\n"
"    nop\n"
"    mac.l @r8+, @r10+\n"
"    add #-36, r10\n"
"    mov.l @(20, r6), r0\n"              /* DVDNTL: the quotient of the pending vertex */
"    mov.l @(24, r14), r6\n"             /* cx */
"    sts mach, r4\n"
"    sts macl, r3\n"
"    dmuls.l r11, r0\n"
"    xtrct r4, r3\n"
"    add r5, r3\n"                       /* z */
"    mov.l @(28, r14), r5\n"             /* cy */
"    SCREEN_POSITION 20f\n"
     /* behind the near plane: the slow path */
"21: mov.l @(12, r14), r0\n"
"    mov r1, r11\n"
"    cmp/ge r3, r0\n"
"    bt 8f\n"
     /* k = pd / z in the background: the vertex is pending */
"    mov.l 7f, r1\n"
"    mov r2, r12\n"
"    mov.l @(16, r14), r2\n"
"    mov r3, r7\n"
"    mov.l r3, @(0, r1)\n"               /* DVSR */
"    mov.l @(20, r14), r3\n"
"    mov.l r2, @(16, r1)\n"              /* DVDNTH */
"    mov.l r3, @(20, r1)\n"              /* DVDNTL: starts the division */
"    mov r13, r0\n"
"    mov r9, r13\n"
"9:  mov.l @(44, r14), r1\n"
"    nop\n"
"    cmp/hs r1, r8\n"
"    bf.s 5b\n"
"    add #8, r9\n"
     /* the last 2 vertices */
"    WRITE_VERTEX r0\n"
"    mov.l 7f, r6\n"
"    mov #-128, r0\n"
"    and r0, r7\n"
"    mov.l @(20, r6), r0\n"
"    mov.l @(24, r14), r6\n"
"    dmuls.l r11, r0\n"
"    mov.l @(28, r14), r5\n"
"    SCREEN_POSITION 22f\n"
"23: WRITE_VERTEX r13\n"
"    add #16, r15\n"
"    lds.l @r15+, pr\n"
"    mov.l @r15+, r14\n"
"    mov.l @r15+, r13\n"
"    mov.l @r15+, r12\n"
"    mov.l @r15+, r11\n"
"    mov.l @r15+, r10\n"
"    mov.l @r15+, r9\n"
"    rts\n"
"    mov.l @r15+, r8\n"
"8:  WRITE_VERTEX r13\n"
"    mov r14, r4\n"
"    mov r9, r5\n"
"    mov r1, r6\n"
"    mov r2, r7\n"
"    mov.l 10f, r0\n"
"    jsr @r0\n"
"    mov.l r3, @-r15\n"
"    add #4, r15\n"
"    mov #0, r11\n"
"    mov #0, r12\n"
"    mov r15, r13\n"
"    bra 9b\n"
"    mov r15, r0\n"
"20: bsr 30f\n"
"    nop\n"
"    bra 21b\n"
"    nop\n"
"22: bsr 30f\n"
"    nop\n"
"    bra 23b\n"
"    nop\n"
     /* outside of the screen: the second word with the outcode */
"30: SCREEN_CODE\n"
"    or r0, r7\n"
"    rts\n"
"    mov r7, r6\n"
"    .align 2\n"
"7:  .long 0xFFFFFF00\n"
"10: .long ___jo_3d_project_slow\n"
"    .popsection\n"
);
#endif

/** @brief Project vertices with no remaining rotation (same loop as __jo_3d_transform_loop(), without the dot products)
 *  @param unused (the columns of __jo_3d_transform_loop())
 *  @param in Vertices ready for translation (x, y, z)
 *  @param out Vertices (output)
 *  @param k Parameters (k->end: end of the input vertices, at least one vertex)
 */
extern void                                 __jo_3d_project_loop(const jo_fixed *unused, const jo_fixed *in, jo_3d_vertex *out,
                                                                 const jo_3d_transform_params * const k);

/** @brief Transform the vertices with the DSP and project them (see jo_3d_transform_vertices()): the DSP rotates a batch
 *  while the CPU projects the previous one with the assembly loop (the results are the ones of the CPU)
 *  @param k Parameters of the assembly loop (k->end is set for each batch)
 */
static __attribute__((noinline)) void      jo_3d_transform_vertices_dsp(jo_3d_cpu_context * const ctx, const jo_pos3D_fixed *in, const unsigned int count,
                                                                         jo_3d_transform_params * const k)
{
    jo_fixed                                (*m)[3];
    unsigned int                            matrix[9];
    unsigned int                            first;
    unsigned int                            n;
    unsigned int                            next;
    unsigned int                            buffer;
    register unsigned int                   i;
    const jo_fixed                          *r;

    m = ctx->matrix;
    // Rows of the 3 x 3 part: output i = x * m[0][i] + y * m[1][i] + z * m[2][i]
    for (JO_ZERO(i); i < 3; ++i)
    {
        matrix[3 * i] = m[0][i];
        matrix[3 * i + 1] = m[1][i];
        matrix[3 * i + 2] = m[2][i];
    }
    // The DSP may still finish the last batch of the previous object
    jo_dsp_wait();
    jo_dsp_write_data(0, 0, matrix, 9);
    n = JO_MIN(count, JO_3D_DSP_BATCH);
    JO_ZERO(buffer);
    jo_3d_dsp_start_batch(in, __jo_3d_dsp_results[0], n);
    for (JO_ZERO(first); first < count; first = next, buffer ^= 1)
    {
        next = first + n;
        jo_dsp_wait();
        // The next batch is transformed while the CPU projects this one
        if (next < count)
            jo_3d_dsp_start_batch(in + next, __jo_3d_dsp_results[buffer ^ 1], JO_MIN(count - next, JO_3D_DSP_BATCH));
        // The DMA of the DSP wrote the memory: the cache may hold old values
        r = __jo_3d_dsp_results[buffer];
#ifndef JO_PC // (no cache to purge)
        for (JO_ZERO(i); i < n * 3 * sizeof(jo_fixed); i += JO_SH2_CACHE_LINE_SIZE)
            *(volatile unsigned int *)(JO_SH2_CACHE_PURGE_AREA | ((unsigned int)r + i)) = 0;
#endif
        k->end = (const jo_pos3D_fixed *)(r + 3 * n);
        __jo_3d_project_loop(JO_NULL, r, ctx->vertices + first, k);
        n = JO_MIN(count - next, JO_3D_DSP_BATCH);
    }
}

/** @brief Transform the vertices of an object in view space and project them on the screen
 *  @param in Vertices (model space)
 *  @param count Vertex count
 *  @param near_z Near clipping distance (the vertices nearer are not projected)
 *  @param cx Horizontal center of the projection (screen pixels)
 *  @param cy Vertical center of the projection (screen pixels)
 *  @param right Right of the screen (system clipping)
 *  @param bottom Bottom of the screen (system clipping)
 *  @remarks The perspective division of a vertex is computed by the division unit while the next vertex is transformed
 *  @remarks A vertex behind the near plane, or very far outside of the screen, keeps its view space position
 *  @remarks The DSP transforms the vertices when it is enabled for this CPU (see jo_3d_enable_dsp())
 */
/** @brief The parameters of the transformation that come from the window and from the projection of a CPU (the same for
 *  all the objects drawn with them)
 */
static  __jo_force_inline void              jo_3d_set_transform_view(const jo_3d_cpu_context * const ctx, jo_3d_transform_params * const k,
                                                                     const jo_fixed near_z, const int cx, const int cy, const int right,
                                                                     const int bottom)
{
    const jo_fixed                          pd = *ctx->projection_distance;
    const int                               guard = *ctx->guard_band;

    k->near_z = near_z;
    k->pd = pd;
    k->pd_high = pd >> 16;
    k->pd_low = pd << 16;
    k->cx = cx;
    k->cy = cy;
    k->right = right;
    k->bottom = bottom;
    k->guard = guard;
    k->far = JO_3D_FAR_LIMIT;
    k->right_guard = right + guard;
    k->bottom_guard = bottom + guard;
    k->view_delta = (int)((char *)ctx->view - (char *)ctx->vertices);
}

/** @brief Transform and project the points of an object with the matrix of a CPU
 *  @param k Parameters set by jo_3d_set_transform_view() (the translation and the end of the points are written here)
 */
static  __jo_force_inline void              jo_3d_transform_with(jo_3d_cpu_context * const ctx, const jo_pos3D_fixed *in, const unsigned int count,
                                                                 jo_3d_transform_params * const k)
{
    jo_fixed                                (*m)[3];
    jo_fixed                                columns[3][3];

    k->end = in + count;
    m = ctx->matrix;
    __jo_pc_drawn_with(m[0], in, (int)count);
    k->tx = m[3][0];
    k->ty = m[3][1];
    k->tz = m[3][2];
    if (__jo_3d_dsp_cpu == (ctx->slave ? 1 : 0) && count >= JO_3D_DSP_MIN_VERTICES && jo_3d_dsp_can_read(in))
    {
        jo_3d_transform_vertices_dsp(ctx, in, count, k);
        return;
    }
    // A pure translation can use the projection loop directly.
    if (m[0][0] == JO_FIXED_1 && m[1][1] == JO_FIXED_1 && m[2][2] == JO_FIXED_1 &&
        (m[0][1] | m[0][2] | m[1][0] | m[1][2] | m[2][0] | m[2][1]) == 0)
    {
        __jo_3d_project_loop(JO_NULL, (const jo_fixed *)in, ctx->vertices, k);
        return;
    }
    // Columns of the matrix are contiguous for jo_fixed_dot() (multiply and accumulate unit)
    jo_3d_get_columns(m, columns);
    __jo_3d_transform_loop((const jo_fixed *)columns, in, ctx->vertices, k);
}

JO_3D_HOT_CODE(12) static __attribute__((noinline)) void      jo_3d_transform_vertices(jo_3d_cpu_context * const ctx, const jo_pos3D_fixed *in, const unsigned int count,
                                                                     const jo_fixed near_z, const int cx, const int cy, const int right, const int bottom)
{
    jo_3d_transform_params                  k;

    if (count == 0)
        return;
    jo_3d_set_transform_view(ctx, &k, near_z, cx, cy, right, bottom);
    jo_3d_transform_with(ctx, in, count, &k);
}

/** @brief Transform and project the points of an object given by ranges (see jo_3d_mesh_draw_points_ranges())
 *  @param in Points of the object (model space)
 *  @param count Points of the object (the ranges beyond are cut)
 */
static __attribute__((noinline)) void      jo_3d_transform_point_ranges(jo_3d_cpu_context * const ctx, const jo_pos3D_fixed * const in,
                                                                         const unsigned int count, const jo_fixed near_z, const int cx,
                                                                         const int cy, const int right, const int bottom)
{
    jo_3d_vertex * const                    base = ctx->vertices;
    jo_3d_view_position * const             view = ctx->view;
    const jo_3d_polygon_range               *range;
    const jo_3d_polygon_range * const       end = ctx->point_ranges + ctx->point_range_count;

    for (range = ctx->point_ranges; range < end; ++range)
    {
        if (range->first >= count)
            continue;
        ctx->vertices = base + range->first;
        ctx->view = view + range->first;
        jo_3d_transform_vertices(ctx, in + range->first, JO_MIN(range->count, count - range->first), near_z, cx, cy, right, bottom);
    }
    ctx->vertices = base;
    ctx->view = view;
}

/** @brief Transform and project the vertices of the parts of an object, each one with its matrix (the bones of a
 *  skeleton, see jo_3d_transform_vertices()): the parameters of the assembly loop are set once, then the matrix and the
 *  vertices of each part (about 20 parts for a character: the setup of each call cost about a tenth)
 *  @param in Vertices of the object (model space)
 *  @param count Vertices of the object (the parts beyond are skipped)
 */
static __attribute__((noinline)) void      jo_3d_transform_parts(jo_3d_cpu_context * const ctx, const jo_pos3D_fixed * const in,
                                                                  const unsigned int count, const jo_fixed near_z, const int cx,
                                                                  const int cy, const int right, const int bottom)
{
    jo_3d_transform_params                  k;
    jo_fixed                                columns[3][3];
    jo_fixed                                (*m)[3];
    jo_3d_vertex                            *base;
    jo_3d_view_position                     *view;
    jo_fixed                                (*matrix)[3];
    const jo_3d_part                        *part;
    int                                     i;
    jo_fixed                                pd;
    int                                     guard;

    base = ctx->vertices;
    view = ctx->view;
    matrix = ctx->matrix;
    pd = *ctx->projection_distance;
    guard = *ctx->guard_band;
    k.near_z = near_z;
    k.pd = pd;
    k.pd_high = pd >> 16;
    k.pd_low = pd << 16;
    k.cx = cx;
    k.cy = cy;
    k.right = right;
    k.bottom = bottom;
    k.guard = guard;
    k.far = JO_3D_FAR_LIMIT;
    k.right_guard = right + guard;
    k.bottom_guard = bottom + guard;
    // (the vertices and their view space positions move together: the same distance for all the parts)
    k.view_delta = (int)((char *)view - (char *)base);
    for (JO_ZERO(i), part = ctx->parts; i < ctx->part_count; ++i, ++part)
    {
        if (part->first + part->count > count || part->count == 0)
            continue;
        ctx->vertices = base + part->first;
        ctx->view = view + part->first;
        // (the DSP: the general function)
        if (__jo_3d_dsp_cpu == (ctx->slave ? 1 : 0))
        {
            ctx->matrix = part->matrix;
            jo_3d_transform_vertices(ctx, in + part->first, part->count, near_z, cx, cy, right, bottom);
            continue;
        }
        m = part->matrix;
        jo_3d_get_columns(m, columns);
        k.tx = m[3][0];
        k.ty = m[3][1];
        k.tz = m[3][2];
        k.end = in + part->first + part->count;
        __jo_pc_drawn_with(m[0], in + part->first, (int)part->count);
        __jo_3d_transform_loop((const jo_fixed *)columns, in + part->first, ctx->vertices, &k);
    }
    ctx->vertices = base;
    ctx->view = view;
    ctx->matrix = matrix;
}

/** @brief Vertex of a polygon during the clipping (view space) */
typedef struct
{
    jo_fixed                                x;
    jo_fixed                                y;
    jo_fixed                                z;
    jo_fixed                                u;      // Position in the original polygon (0 to 1), to interpolate the gouraud shading
    jo_fixed                                v;
}                                           jo_3d_clip_vertex;

/** @brief Clipping context of an object (computed once by __jo_3d_draw(), when a polygon must be clipped) */
typedef struct
{
    bool                                    ready;
    jo_fixed                                inverse_pd;     // 1 / projection distance
    jo_fixed                                planes[4];      // Edges of the screen: left, right, top, bottom (|x| or |y| / z at the limit)
}                                           jo_3d_clip_context;

/** @brief The last clipping context computed by a CPU and what it comes from: the next objects of the window have the same one */
typedef struct
{
    jo_fixed                                pd;
    int                                     cx;
    int                                     cy;
    int                                     right;
    int                                     bottom;
    jo_3d_clip_context                      context;
}                                           jo_3d_known_clip;

/** @brief The one of the master CPU, the one of the slave CPU */
static jo_3d_known_clip                     __jo_3d_known_clips[2];

/** @brief Read the 4 colors of a gouraud table in the VDP1 VRAM: 2 32 bits reads (a read of the VRAM is slow, the table
 *  is 8 bytes aligned)
 *  @param table_address Gouraud table address / 8
 *  @param table The 4 colors (A, B, C, D)
 */
static __jo_force_inline void               jo_3d_read_gouraud_table(const unsigned short table_address, unsigned short table[4])
{
    const volatile unsigned int             *source;
    unsigned int                            ab;
    unsigned int                            cd;

    source = (const volatile unsigned int *)(JO_VDP1_VRAM + JO_MULT_BY_8(table_address));
    ab = source[0];
    cd = source[1];
    table[0] = (unsigned short)(ab >> 16);
    table[1] = (unsigned short)ab;
    table[2] = (unsigned short)(cd >> 16);
    table[3] = (unsigned short)cd;
}

/** @brief View space coordinate of a projected vertex: (screen - center) * z / projection distance
 *  @param d Screen position - center of the window (a short: |d| < 2^16)
 *  @param z Depth
 *  @param inverse_pd 1 / projection distance (see jo_3d_clip_context)
 *  @return d * z * inverse_pd >> 16, exactly
 *  @remarks d * inverse_pd fits in 32 bits when |inverse_pd| < 2^15 (projection distance > 2): one 32 x 32 -> 64 bits product
 *  (dmuls.l) instead of a 64 x 64 bits product, the same result (the exact product fits in 64 bits in both cases)
 */
static __jo_force_inline jo_fixed           jo_3d_unproject(const int d, const jo_fixed z, const jo_fixed inverse_pd)
{
    if (inverse_pd < 32768 && inverse_pd > -32768)
        return ((jo_fixed)(((long long)(d * inverse_pd) * z) >> 16));
    return ((jo_fixed)((((long long)d * z) * inverse_pd) >> 16));
}

/** @brief View space position of a vertex of the current object (a polygon clipped or drawn in parts): kept for the vertices
 *  behind the near plane or very far outside of the screen (JO_3D_CODE_VIEW), the others transformed again from the points
 *  of the object (taken back from their rounded screen positions, the error was half a pixel x the depth / the projection
 *  distance: 1.5 units for a corner 500 units away, 12 pixels where the polygon is cut by the near plane; the line of the
 *  cut of a big floor 2 to 5 pixels short, a wedge of background under it, tests/harness/glitch.py), else from the screen
 *  @param ctx CPU context
 *  @param v Vertex
 *  @param w Window (projection center)
 *  @param inverse_pd 1 / projection distance
 *  @param out View space position (x, y, z)
 */
static void                                 jo_3d_vertex_view(const jo_3d_cpu_context * const ctx, const jo_3d_vertex * const v,
                                                              const jo_vdp1_window * const w, const jo_fixed inverse_pd, jo_fixed out[3])
{
    const jo_3d_view_position               *position;
    const jo_3d_part                        *part;
    jo_fixed                                (*m)[3];
    jo_pos3D_fixed                          p;
    unsigned int                            index;
    int                                     i;

    out[2] = JO_3D_VERTEX_Z(v);
    if (v->zc & JO_3D_CODE_VIEW)
    {
        position = JO_3D_VIEW_POSITION(ctx, v);
        out[0] = position->x;
        out[1] = position->y;
        return;
    }
    // (a vertex of the object: its index in the array of the CPU; the matrix of its part (the bones of a skeleton))
    index = (unsigned int)((const char *)v - (const char *)ctx->vertices) / sizeof(jo_3d_vertex);
    if (ctx->points != JO_NULL && v >= ctx->vertices && index < ctx->point_count)
    {
        m = ctx->matrix;
        if (ctx->parts != JO_NULL)
            for (JO_ZERO(i), part = ctx->parts; i < ctx->part_count; ++i, ++part)
                if (index - part->first < part->count)
                {
                    m = part->matrix;
                    break;
                }
        jo_3d_transform_point_by((const jo_fixed (*)[3])m, &ctx->points[index], &p);
        out[0] = p.x;
        out[1] = p.y;
        return;
    }
    out[0] = jo_3d_unproject(JO_3D_VERTEX_X(v) - JO_3D_WINDOW_CX(w), out[2], inverse_pd);
    out[1] = jo_3d_unproject(JO_3D_VERTEX_Y(v) - JO_3D_WINDOW_CY(w), out[2], inverse_pd);
}

/** @brief Clip a polygon against one plane (Sutherland-Hodgman)
 *  @param in Input polygon
 *  @param n Input vertex count
 *  @param out Output polygon
 *  @param plane 0: near, 1: left, 2: right, 3: top, 4: bottom
 *  @param near_z Near clipping distance
 *  @param context Clipping context
 *  @return Output vertex count, -1 if the polygon is inside (it is not copied)
 */
static int                                  jo_3d_clip_plane(const jo_3d_clip_vertex * const in, const int n, jo_3d_clip_vertex * const out,
                                                             const int plane, const jo_fixed near_z, const jo_3d_clip_context * const context)
{
    register int                            i;
    int                                     count;
    jo_fixed                                d[JO_3D_CLIP_MAX_VERTICES];
    const jo_3d_clip_vertex                 *a;
    const jo_3d_clip_vertex                 *b;
    jo_fixed                                t;
    jo_fixed                                da;
    jo_fixed                                db;
    jo_fixed                                dt;
    const jo_3d_clip_vertex                 *tmp;
    int                                     outside;
    int                                     next;
    jo_fixed                                k;

    JO_ZERO(outside);
    // Signed distance to the plane (positive inside): the plane chosen once, not for each vertex. Divided by 8: the
    // distances and their differences of 2 vertices far from the camera (more than 16384 units, on both sides)
    // overflowed, the point of the edge on the plane was wrong (spikes on a sky box or a huge ground). The signs and
    // the ratios don't change
    switch (plane)
    {
        case 0:
            for (JO_ZERO(i); i < n; ++i)
                outside |= (d[i] = (in[i].z >> 3) - (near_z >> 3));
            break;
        case 1:
            k = context->planes[0];
            for (JO_ZERO(i); i < n; ++i)
                outside |= (d[i] = (in[i].x >> 3) + (jo_fixed_mult(in[i].z, k) >> 3));
            break;
        case 2:
            k = context->planes[1];
            for (JO_ZERO(i); i < n; ++i)
                outside |= (d[i] = (jo_fixed_mult(in[i].z, k) >> 3) - (in[i].x >> 3));
            break;
        case 3:
            k = context->planes[2];
            for (JO_ZERO(i); i < n; ++i)
                outside |= (d[i] = (in[i].y >> 3) + (jo_fixed_mult(in[i].z, k) >> 3));
            break;
        default:
            k = context->planes[3];
            for (JO_ZERO(i); i < n; ++i)
                outside |= (d[i] = (jo_fixed_mult(in[i].z, k) >> 3) - (in[i].y >> 3));
            break;
    }
    // The sign bit is set if any vertex is outside.
    if (outside >= 0)
        return (-1);
    JO_ZERO(count);
    for (JO_ZERO(i); i < n; ++i)
    {
        next = i + 1 < n ? i + 1 : 0;
        a = &in[i];
        b = &in[next];
        // Very unlikely (concave polygon): the vertices that don't fit are ignored
        if (count >= JO_3D_CLIP_MAX_VERTICES - 1)
            break;
        if (d[i] >= 0)
            out[count++] = *a;
        if ((d[i] >= 0) == (d[next] >= 0))
            continue;
        // Intersection of the edge with the plane, always computed from the inside vertex: a neighbor polygon that
        // shares the edge (in the other direction) gets exactly the same point (no gap between them after the rounding)
        da = d[i];
        db = d[next];
        if (da < 0)
        {
            tmp = a;
            a = b;
            b = tmp;
            dt = da;
            da = db;
            db = dt;
        }
        t = jo_fixed_div(da, da - db);
        // (the differences of 2 far vertices halved: they overflowed too)
        out[count].x = a->x + (jo_fixed_mult((b->x >> 1) - (a->x >> 1), t) << 1);
        out[count].y = a->y + (jo_fixed_mult((b->y >> 1) - (a->y >> 1), t) << 1);
        out[count].z = plane == 0 ? near_z : a->z + (jo_fixed_mult((b->z >> 1) - (a->z >> 1), t) << 1);
        out[count].u = a->u + jo_fixed_mult(b->u - a->u, t);
        out[count].v = a->v + jo_fixed_mult(b->v - a->v, t);
        ++count;
    }
    return (count);
}

/** @brief Prepare the clipping context of an object (once, when a polygon of it is clipped or drawn in parts): 5 divisions,
 *  only when the window or the projection of the CPU changes */
static void                                 jo_3d_ready_clip_context(const jo_3d_cpu_context * const ctx, const jo_vdp1_window * const w,
                                                                     const int right, const int bottom, jo_3d_clip_context * const context)
{
    jo_3d_known_clip                        *known;
    jo_fixed                                pd;
    int                                     cx;
    int                                     cy;

    if (context->ready)
        return;
    known = &__jo_3d_known_clips[ctx->slave ? 1 : 0];
    pd = *ctx->projection_distance;
    cx = JO_3D_WINDOW_CX(w);
    cy = JO_3D_WINDOW_CY(w);
    if (!known->context.ready || known->pd != pd || known->cx != cx || known->cy != cy || known->right != right || known->bottom != bottom)
    {
        known->pd = pd;
        known->cx = cx;
        known->cy = cy;
        known->right = right;
        known->bottom = bottom;
        known->context.ready = true;
        known->context.inverse_pd = jo_fixed_div(JO_FIXED_1, pd);
        known->context.planes[0] = jo_fixed_div(JO_MULT_BY_65536(cx + JO_3D_CLIP_MARGIN), pd);
        known->context.planes[1] = jo_fixed_div(JO_MULT_BY_65536(right + JO_3D_CLIP_MARGIN - cx), pd);
        known->context.planes[2] = jo_fixed_div(JO_MULT_BY_65536(cy + JO_3D_CLIP_MARGIN), pd);
        known->context.planes[3] = jo_fixed_div(JO_MULT_BY_65536(bottom + JO_3D_CLIP_MARGIN - cy), pd);
    }
    *context = known->context;
}

/** @brief The sort key of all the parts of a polygon for JO_3D_SORT_MIN, JO_3D_SORT_MAX and JO_3D_SORT_PREVIOUS
 *  (ctx->forced_key, -1: each part its own key) */
static void                                 jo_3d_set_forced_key(jo_3d_cpu_context * const ctx, jo_3d_vertex * const v[4],
                                                                 const jo_3d_polygon_attribute * const a)
{
    switch (a->sort & JO_3D_SORT_MASK)
    {
        case JO_3D_SORT_MIN:
            ctx->forced_key = JO_MAX(0, JO_MIN(JO_MIN(v[0]->zc, v[1]->zc), JO_MIN(v[2]->zc, v[3]->zc)) & ~JO_3D_CODE_MASK);
            break;
        case JO_3D_SORT_MAX:
            ctx->forced_key = JO_MAX(JO_MAX(v[0]->zc, v[1]->zc), JO_MAX(v[2]->zc, v[3]->zc)) & ~JO_3D_CODE_MASK;
            break;
        case JO_3D_SORT_PREVIOUS:
            ctx->forced_key = ctx->previous_polygon_z;
            break;
        default:
            ctx->forced_key = -1;
            break;
    }
}

/** @brief The distortion of the texture (pixels) over which the parts of a polygon are sorted on their own depths: the cuts for
 *  a smaller distortion don't change the order of the polygons (a lamp against a ceiling: the finer parts of the ceiling
 *  near the camera were drawn over it), the parts keep the key of the bigger part they are cut from */
# define JO_3D_SORT_ERROR                   (8)

/** @brief The distortion over which the parts of a texture are sorted on their own (see JO_3D_SORT_ERROR) */
static  __jo_force_inline int               jo_3d_sort_error(const jo_3d_texture_tiles * const tiles)
{
    return (tiles != JO_NULL && tiles->error != 0 ? tiles->error : JO_3D_SORT_ERROR);
}

/** @brief Sort key of a polygon or a part: its center */
static  __jo_force_inline jo_fixed          jo_3d_center_key(const jo_fixed z0, const jo_fixed z1, const jo_fixed z2, const jo_fixed z3)
{
    return (JO_MAX(0, (JO_DIV_BY_4(z0) + JO_DIV_BY_4(z1) + JO_DIV_BY_4(z2) + JO_DIV_BY_4(z3)) & ~JO_3D_CODE_MASK));
}

/** @brief Clip a polygon with the near plane and the edges of the screen
 *  @param ctx CPU context (the view space positions of its vertices)
 *  @param in Vertices of the polygon
 *  @param view View space positions of the vertices (JO_NULL: vertices of the CPU, see jo_3d_cpu_context.view)
 *  @param codes OR of the codes of the vertices
 *  @param near_z Near clipping distance
 *  @param w Window (projection center)
 *  @param right Right of the screen (system clipping)
 *  @param bottom Bottom of the screen (system clipping)
 *  @param context Clipping context of the object
 *  @param out Clipped polygon (screen positions, u and v)
 *  @return Vertex count of the clipped polygon (0 if nothing is visible)
 *  @remarks The VDP1 maps the whole texture on each part of the polygon: the texture is distorted (not the gouraud shading)
 */
static int                                  jo_3d_clip_polygon(const jo_3d_cpu_context * const ctx, jo_3d_vertex * const in[4],
                                                               const jo_fixed (* const view)[3], const unsigned int codes, const jo_fixed near_z,
                                                               const jo_vdp1_window * const w, const int right, const int bottom,
                                                               jo_3d_clip_context * const context, jo_3d_clip_vertex out[JO_3D_CLIP_MAX_VERTICES])
{
    jo_fixed                                exact[3];
    register int                            i;
    int                                     n;
    int                                     count;
    int                                     plane;
    jo_3d_clip_vertex                       buffer[JO_3D_CLIP_MAX_VERTICES];
    jo_3d_clip_vertex                       *src;
    jo_3d_clip_vertex                       *dst;
    jo_3d_clip_vertex                       *tmp;
    jo_fixed                                pd;
    jo_fixed                                k;
    unsigned int                            sides;
    unsigned int                            side;
    static const jo_fixed                   u[4] = {0, JO_FIXED_1, JO_FIXED_1, 0};
    static const jo_fixed                   v[4] = {0, 0, JO_FIXED_1, JO_FIXED_1};

    pd = *ctx->projection_distance;
    jo_3d_ready_clip_context(ctx, w, right, bottom, context);
    // View space positions: (screen - center) * z / projection distance for the projected vertices.
    // A triangle (the last 2 vertices are the same) has 3 vertices
    n = in[3] == in[2] ? 3 : 4;
    // Planes to check: the sides of the screen the vertices are outside of (the vertices behind the near plane or very far
    // outside too: the sides of the view volume, planes through the camera and the edges of the screen, exact, see
    // jo_3d_side_code(); all the sides before: a polygon of the ground cut by the near plane was clipped by the 5 planes)
    JO_ZERO(sides);
    for (JO_ZERO(i); i < n; ++i)
    {
        sides |= JO_3D_VERTEX_CODE(in[i]) & JO_3D_CODE_SCREEN;
        if (view != JO_NULL)
        {
            out[i].x = view[i][0];
            out[i].y = view[i][1];
            out[i].z = view[i][2];
        }
        else
        {
            jo_3d_vertex_view(ctx, in[i], w, context->inverse_pd, exact);
            out[i].x = exact[0];
            out[i].y = exact[1];
            out[i].z = exact[2];
        }
        out[i].u = u[i];
        out[i].v = v[i];
    }
    // Near plane, then the edges of the screen (the vertices of the near plane are usually outside of the screen)
    src = out;
    dst = buffer;
    // (the bit of the side of the plane: a shift by a variable is a call of the library of the compiler)
    for (JO_ZERO(plane), side = JO_3D_CODE_LEFT; plane < 5 && n > 0; ++plane)
    {
        if (plane > 1)
            side = JO_MULT_BY_2(side);
        if (plane == 0 ? !(codes & JO_3D_CODE_NEAR) : !(sides & side))
            continue;
        count = jo_3d_clip_plane(src, n, dst, plane, near_z, context);
        if (count < 0)
            continue;
        n = count;
        tmp = src;
        src = dst;
        dst = tmp;
    }
    if (n < 3)
        return (0);
    if (src != out)
        for (JO_ZERO(i); i < n; ++i)
            out[i] = src[i];
    // Projection (the vertices are on the screen): the division of the next vertex is computed during the projection
    jo_fixed_div_start(pd, out[0].z);
    for (JO_ZERO(i); i < n; ++i)
    {
        k = jo_fixed_div_result();
        if (i + 1 < n)
            jo_fixed_div_start(pd, out[i + 1].z);
        out[i].x = JO_3D_WINDOW_CX(w) + jo_fixed_mult_to_int(out[i].x, k);
        out[i].y = JO_3D_WINDOW_CY(w) + jo_fixed_mult_to_int(out[i].y, k);
    }
    return (n);
}

/** @brief Gouraud color of a point of a polygon (bilinear interpolation of the colors of the 4 vertices)
 *  @param colors Colors of the vertices (gouraud table)
 *  @param u Position (0 to 1) from the vertex 0 to the vertex 1
 *  @param v Position (0 to 1) from the vertex 0 to the vertex 3
 *  @return RGB 555 color
 */
static unsigned short                       jo_3d_gouraud_color(const unsigned short * const colors, const jo_fixed u, const jo_fixed v)
{
    int                                     wu;
    int                                     wv;
    int                                     w[4];
    int                                     r;
    int                                     g;
    int                                     b;
    register int                            i;

    // A vertex of the original polygon (most vertices of a clipped polygon)
    if ((u == 0 || u == JO_FIXED_1) && (v == 0 || v == JO_FIXED_1))
        return (colors[v == 0 ? (u == 0 ? 0 : 1) : (u == 0 ? 3 : 2)]);
    // Weights of the 4 corners (8 bits u and v, the sum is 65536). u and v can be a little outside of 0 to 1 (rounding of the intersections)
    // (unsigned shifts: a signed shift by 8 is a call of the library of the compiler)
    wu = u <= 0 ? 0 : (u >= JO_FIXED_1 ? 256 : (int)((unsigned int)u >> 8));
    wv = v <= 0 ? 0 : (v >= JO_FIXED_1 ? 256 : (int)((unsigned int)v >> 8));
    w[0] = (256 - wu) * (256 - wv);
    w[1] = wu * (256 - wv);
    w[2] = wu * wv;
    w[3] = (256 - wu) * wv;
    // Constant shifts only (the SH-2 has no barrel shifter)
    r = JO_DIV_BY_2(JO_FIXED_1);
    g = JO_DIV_BY_2(JO_FIXED_1);
    b = JO_DIV_BY_2(JO_FIXED_1);
    for (JO_ZERO(i); i < 4; ++i)
    {
        r += (colors[i] & JO_3D_RGB_COMPONENT_MASK) * w[i];
        g += ((colors[i] >> 5) & JO_3D_RGB_COMPONENT_MASK) * w[i];
        b += ((colors[i] >> 10) & JO_3D_RGB_COMPONENT_MASK) * w[i];
    }
    return ((colors[0] & JO_COLOR_SATURN_MSB) | (r >> 16) | ((g >> 16) << 5) | ((b >> 16) << 10));
}

/** @brief A point between 2 values (a coordinate of 2 points): a + (b - a) x t, a shift for the middle (the same value as the
 *  product: both round down) */
static  __jo_force_inline jo_fixed          jo_3d_between(const jo_fixed a, const jo_fixed b, const jo_fixed t)
{
    return (t == JO_DIV_BY_2(JO_FIXED_1) ? a + JO_DIV_BY_2(b - a) : a + jo_fixed_mult(b - a, t));
}

/** @brief The red and the blue of a RGB 555 color in a word, its green 16 bits higher: room over each one to add 4 colors */
# define JO_3D_RGB_RED_BLUE                 (0x7c1f)
# define JO_3D_RGB_GREEN                    (0x03e0)
# define JO_3D_RGB_SPREAD(COLOR)            (((unsigned int)(COLOR) & JO_3D_RGB_RED_BLUE) | (((unsigned int)(COLOR) & JO_3D_RGB_GREEN) << 16))
# define JO_3D_RGB_PACK(SPREAD)             ((unsigned short)(((SPREAD) & JO_3D_RGB_RED_BLUE) | (((SPREAD) >> 16) & JO_3D_RGB_GREEN)))
/** @brief 1 in each component of a spread color (see JO_3D_RGB_SPREAD) */
# define JO_3D_RGB_SPREAD_ONE               (0x00200401)

/** @brief Gouraud color of the middle of 2 vertices of a polygon: jo_3d_gouraud_color() at the middle of an edge (the mean of
 *  the 2 colors rounded to the nearest), the 3 components added at once
 *  @param colors Colors of the vertices (gouraud table)
 *  @param a First vertex
 *  @param b Second vertex
 */
static  __jo_force_inline unsigned short    jo_3d_edge_middle_color(const unsigned short * const colors, const int a, const int b)
{
    return ((unsigned short)((colors[0] & JO_COLOR_SATURN_MSB) |
                             JO_3D_RGB_PACK(JO_DIV_BY_2(JO_3D_RGB_SPREAD(colors[a]) + JO_3D_RGB_SPREAD(colors[b]) + JO_3D_RGB_SPREAD_ONE))));
}

/** @brief Gouraud color of the middle of a polygon: jo_3d_gouraud_color() at its middle (the mean of its 4 colors) */
static  __jo_force_inline unsigned short    jo_3d_middle_color(const unsigned short * const colors)
{
    return ((unsigned short)((colors[0] & JO_COLOR_SATURN_MSB) |
                             JO_3D_RGB_PACK(JO_DIV_BY_4(JO_3D_RGB_SPREAD(colors[0]) + JO_3D_RGB_SPREAD(colors[1]) + JO_3D_RGB_SPREAD(colors[2]) +
                                                        JO_3D_RGB_SPREAD(colors[3]) + JO_MULT_BY_2(JO_3D_RGB_SPREAD_ONE)))));
}

/** @brief Gouraud color of a point of a polygon lit in detail by the point lights (bilinear interpolation of the colors of
 *  the 4 points of its grid around it, see __jo_3d_light_detail_grid)
 *  @param detail The colors of the grid
 *  @param u Position (0 to 1) from the vertex 0 to the vertex 1
 *  @param v Position (0 to 1) from the vertex 0 to the vertex 3
 *  @return RGB 555 color
 */
static unsigned short                       jo_3d_light_detail_color(const jo_color * const detail, const jo_fixed u, const jo_fixed v)
{
    unsigned short                          cell[4];
    jo_fixed                                gu;
    jo_fixed                                gv;
    int                                     i;
    int                                     j;

    gu = JO_CLAMP(u, 0, JO_FIXED_1) * JO_3D_LIGHT_DETAIL;
    gv = JO_CLAMP(v, 0, JO_FIXED_1) * JO_3D_LIGHT_DETAIL;
    i = JO_MIN(jo_fixed2int(gu), JO_3D_LIGHT_DETAIL - 1);
    j = JO_MIN(jo_fixed2int(gv), JO_3D_LIGHT_DETAIL - 1);
    cell[0] = detail[j * (JO_3D_LIGHT_DETAIL + 1) + i];
    cell[1] = detail[j * (JO_3D_LIGHT_DETAIL + 1) + i + 1];
    cell[2] = detail[(j + 1) * (JO_3D_LIGHT_DETAIL + 1) + i + 1];
    cell[3] = detail[(j + 1) * (JO_3D_LIGHT_DETAIL + 1) + i];
    return (jo_3d_gouraud_color(cell, gu - jo_int2fixed(i), gv - jo_int2fixed(j)));
}

/** @brief Gouraud color of a point of the polygon drawn: from its grid when it is lit in detail (see jo_3d_light_detail_level()),
 *  else from the colors of its vertices (see jo_3d_gouraud_color()) */
static  __jo_force_inline unsigned short    jo_3d_shade_color(const jo_3d_cpu_context * const ctx, const unsigned short * const colors,
                                                              const jo_fixed u, const jo_fixed v)
{
    return (ctx->light_detail != JO_NULL ? jo_3d_light_detail_color(ctx->light_detail, u, v) : jo_3d_gouraud_color(colors, u, v));
}

/** @brief The colors of the points of a polygon lit in detail cut in n x n parts (see jo_3d_emit_subdivided_polygon()): the
 *  points of its grid (every other point for 2 x 2 parts)
 *  @param detail The colors of its grid
 *  @param colors The colors of the points
 *  @param n Parts per side (2 or 4)
 */
static __attribute__((noinline)) void       jo_3d_light_detail_points(const jo_color * const detail, unsigned short colors[5][5], const int n)
{
    int                                     i;
    int                                     j;

    for (JO_ZERO(j); j <= n; ++j)
        for (JO_ZERO(i); i <= n; ++i)
            colors[j][i] = detail[(j * (JO_3D_LIGHT_DETAIL + 1) + i) * (JO_3D_LIGHT_DETAIL / n)];
}

/** @brief Texture to use for a size on the screen: the VDP1 reads all the texels of a texture, even when it is drawn
 *  small (far away). The smallest copy of the texture that has at least as many texels as pixels on the screen is used
 *  @param sprite_id Texture
 *  @param width Size on the screen (pixels) along the width of the texture
 *  @param height Size on the screen (pixels) along the height of the texture
 *  @return Sprite to use
 */
int __attribute__((noinline, used, externally_visible)) __jo_3d_mipmap_select(const int sprite_id, const int width, const int height)
{
    const jo_3d_texture_mipmaps             *mip;

#ifdef JO_PC
    // (a smaller copy is only faster for the VDP1: here it is seen, the picture has more dots)
    if (__jo_pc_full_models())
        return (sprite_id);
#endif
    mip = __jo_3d_mipmaps[sprite_id];
    if (mip == JO_NULL || mip->levels == 0)
        return (sprite_id);
    // (the limits: see jo_3d_mipmap_limits())
    if (width * height > mip->area[0] || width > mip->width[0] || height > mip->height[0])
        return (sprite_id);
    if (mip->levels < 2 || width * height > mip->area[1] || width > mip->width[1] || height > mip->height[1])
        return (mip->first);
    return (mip->first + 1);
}

/** @brief Compute the sizes on the screen up to which the smaller copies of a texture are used
 *  @param mip Smaller copies
 *  @param texture The texture
 *  @remarks The VDP1 reads a texture entirely even drawn smaller (its cost: max(lines, height) x max(pixels per line, width)):
 *  a smaller copy is used as soon as the polygon has fewer pixels than 11/16 x 11/16 of it (its area: a polygon narrow and
 *  tall takes the copy too, the texture reduced along its width by the VDP1 looked darker, the last texels written
 *  winning), as long as the copy is not magnified more than 2.5 times along a side. The copy is magnified rather than the
 *  texture reduced (as much texture read for the same pixels, and the pattern flickers)
 */
JO_LOW_WORK_RAM_CODE
static void                                 jo_3d_mipmap_limits(jo_3d_texture_mipmaps * const mip, const jo_texture_definition * const texture)
{
    mip->area[0] = JO_3D_MIPMAP_LIMIT(JO_DIV_BY_2(texture->width)) * JO_3D_MIPMAP_LIMIT(JO_DIV_BY_2(texture->height));
    mip->area[1] = JO_3D_MIPMAP_LIMIT(JO_DIV_BY_4(texture->width)) * JO_3D_MIPMAP_LIMIT(JO_DIV_BY_4(texture->height));
    // 2 x size > 2.5 x the size of the texture, 4 x size > 2.5 x...
    mip->width[0] = (unsigned short)JO_DIV_BY_2(JO_MULT_BY_2(texture->width) + JO_DIV_BY_2(texture->width));
    mip->height[0] = (unsigned short)JO_DIV_BY_2(JO_MULT_BY_2(texture->height) + JO_DIV_BY_2(texture->height));
    mip->width[1] = (unsigned short)JO_DIV_BY_4(JO_MULT_BY_2(texture->width) + JO_DIV_BY_2(texture->width));
    mip->height[1] = (unsigned short)JO_DIV_BY_4(JO_MULT_BY_2(texture->height) + JO_DIV_BY_2(texture->height));
}

/** @brief Texture to use for a size on the screen (see __jo_3d_mipmap_select()) */
# define jo_3d_mipmap(SPRITE_ID, WIDTH, HEIGHT) __jo_3d_mipmap_select(SPRITE_ID, WIDTH, HEIGHT)

/** @brief A gouraud table of the set of the frame, shared by the 2 CPUs: the master CPU takes them from the first up, the
 *  slave CPU from the last down (the CPU that draws more polygons near the camera takes more of them)
 *  @param slave The slave CPU
 *  @param count Tables taken by this CPU in the frame (updated)
 *  @param first First table of this CPU (the last one for the slave CPU)
 *  @param max Tables of the set
 *  @param used Tables taken by each CPU (through the cache)
 *  @return Index of the table, -1 if they are all used
 */
static  __jo_force_inline int               jo_3d_frame_table(const bool slave, unsigned int * const count, const unsigned int first,
                                                              const unsigned int max, volatile unsigned int * const used)
{
    int                                     cpu;

    cpu = slave ? 1 : 0;
    // (the count of the other CPU read through the cache: it may take one more meanwhile, the last tables are kept free)
    if (*count + used[1 - cpu] + 1 >= max)
        return (-1);
    used[cpu] = ++*count;
    return ((int)(cpu ? first - (*count - 1) : first + *count - 1));
}

/** @brief A gouraud table of the set of the frame for a part of a clipped polygon (see jo_3d_frame_table())
 *  @param ctx CPU
 *  @return Index of the table (in the tables of JO_VDP1_CLIP_GOURAUD_TABLE_OFFSET), -1 if they are all used (the table of
 *          the whole polygon instead)
 */
static  __jo_force_inline int               jo_3d_clip_table(jo_3d_cpu_context * const ctx)
{
    return (jo_3d_frame_table(ctx->slave, &ctx->clip_table_count, ctx->clip_table_first, ctx->clip_table_max,
                              (volatile unsigned int *)JO_CACHE_THROUGH(__jo_3d_clip_tables_used)));
}

/** @brief Length of an edge for the VDP1: the longest of |dx| and |dy| (the pixels of a line, the lines of a side)
 *  @param xa First vertex (screen position)
 *  @param ya First vertex
 *  @param xb Second vertex
 *  @param yb Second vertex
 *  @return Length
 */
static  __jo_force_inline unsigned int      jo_3d_vdp1_edge_length(const int xa, const int ya, const int xb, const int yb)
{
    int                                     dx;
    int                                     dy;

    dx = JO_ABS(xb - xa);
    dy = JO_ABS(yb - ya);
    return ((unsigned int)JO_MAX(dx, dy));
}

/** @brief Check if the VDP1 draws an untextured quad A B C D faster with its vertices rotated by one (B C D A)
 *  @return true if the rotated quad is faster
 *  @remarks The VDP1 draws max(|AD|, |BC|) + 1 lines from the edge A-D to the edge B-C: |AB| + 1 pixels for the first one,
 *           |DC| + 1 for the last one, about |B + C - A - D| / 2 + 1 for the middle one. A line costs about 12 cycles plus 1 per
 *           pixel (Mednafen, vdp1.c): about (max(|AD|, |BC|) + 1) x (6 x 13 + |AB| + |DC| + 2 x |B + C - A - D|) / 6 cycles
 *           (Simpson's rule over the lines: the quads that are not parallelograms too). The rotated quad draws its lines from
 *           the edge B-A to the edge C-D. The image of an untextured polygon doesn't change (the gouraud colors follow their
 *           vertices)
 *  @remarks Unsigned: inside of the guard band there is no overflow, farther a wrong choice only costs time
 *  @remarks The same test in __jo_3d_polygon_loop()
 */
static  __jo_force_inline bool              jo_3d_polygon_rotation_is_faster(const int x0, const int y0, const int x1, const int y1,
                                                                             const int x2, const int y2, const int x3, const int y3)
{
    unsigned int                            ab;
    unsigned int                            bc;
    unsigned int                            cd;
    unsigned int                            da;
    unsigned int                            middle;
    unsigned int                            rotated_middle;

    ab = jo_3d_vdp1_edge_length(x0, y0, x1, y1);
    bc = jo_3d_vdp1_edge_length(x1, y1, x2, y2);
    cd = jo_3d_vdp1_edge_length(x2, y2, x3, y3);
    da = jo_3d_vdp1_edge_length(x3, y3, x0, y0);
    // |B + C - A - D| and |C + D - A - B|: twice the middle lines
    middle = jo_3d_vdp1_edge_length(x0 + x3, y0 + y3, x1 + x2, y1 + y2);
    rotated_middle = jo_3d_vdp1_edge_length(x0 + x1, y0 + y1, x2 + x3, y2 + y3);
    return ((JO_MAX(ab, cd) + 1) * (78 + bc + da + JO_MULT_BY_2(rotated_middle)) <
            (JO_MAX(da, bc) + 1) * (78 + ab + cd + JO_MULT_BY_2(middle)));
}

#ifdef JO_COMPILE_WITH_3D_FOG_SUPPORT
/*
** Fog of the polygons (see jo_3d_set_fog())
*/

/** @brief Mean colors of the textures for the fog, 0: not computed yet (allocated by the first jo_3d_set_fog(); the mean
 *  colors of __jo_sprite_mean_color are known only for the textures with smaller copies, and choose the drawing of the
 *  thin polygons) */
static unsigned short                       *__jo_3d_fog_mean_colors = JO_NULL;

static unsigned short                       jo_3d_sliver_color(const jo_3d_polygon_attribute * const a);
static unsigned short                       jo_3d_lit_lut_color(const jo_3d_polygon_attribute * const a, const unsigned int color);
static unsigned short                       jo_3d_mean_color(const jo_color * const pixels, const int count);

/** @brief Fog factor of a depth (see jo_3d_set_fog()): the curve between its 2 nearest steps
 *  @param fog Fog
 *  @param z Depth
 *  @return 0 (no fog) to JO_3D_FOG_OPAQUE
 */
static  __jo_force_inline int               jo_3d_fog_factor(const jo_3d_fog * const fog, const jo_fixed z)
{
    unsigned int                            q;
    int                                     i;
    int                                     f;

    if (z <= fog->start)
        return (0);
    if (z >= fog->end)
        return (JO_3D_FOG_OPAQUE);
    // (z - start < end - start: the step is below JO_3D_FOG_CURVE_STEPS)
    q = (unsigned int)(((unsigned long long)(unsigned int)(z - fog->start) * fog->scale) >> 32);
    i = (int)(q >> JO_3D_FOG_FRACTION_BITS);
    f = fog->curve[i];
    // (jo_shift_right8(): the same shift without a routine of the library, the difference can be negative)
    return (f + jo_shift_right8((fog->curve[i + 1] - f) * (int)(q & JO_3D_FOG_FRACTION_MASK)));
}

/** @brief Mean color of the pixels of a 16 colors texture that are not transparent (the color 0)
 *  @param sprite_id Texture
 *  @param lut Its color lookup table (address / 8)
 *  @return The color, 0: all transparent
 */
static unsigned short                       jo_3d_lut_mean_color(const int sprite_id, const unsigned int lut)
{
    const volatile unsigned int             *source;
    const volatile unsigned short           *colors;
    unsigned int                            count[JO_3D_FOG_LUT_COLORS];
    unsigned int                            sum[JO_3D_FOG_COMPONENTS];
    unsigned int                            n;
    unsigned int                            color;
    unsigned int                            word;
    int                                     words;
    int                                     i;
    int                                     k;

    jo_memset(count, 0, sizeof(count));
    // (by 32 bits: the VRAM is slow; the width of a 16 colors texture is a multiple of 8, its pixels a multiple of 4 bytes)
    source = (const volatile unsigned int *)(JO_VDP1_VRAM + JO_MULT_BY_8(__jo_sprite_def[sprite_id].adr));
    words = __jo_sprite_def[sprite_id].width * __jo_sprite_def[sprite_id].height / JO_3D_FOG_PIXELS_PER_WORD;
    for (JO_ZERO(i); i < words; ++i)
    {
        word = source[i];
        for (JO_ZERO(k); k < JO_3D_FOG_PIXELS_PER_WORD; ++k, word >>= JO_3D_FOG_PIXEL_BITS)
            ++count[word & JO_3D_FOG_PIXEL_MASK];
    }
    colors = (const volatile unsigned short *)(JO_VDP1_VRAM + JO_MULT_BY_8(lut));
    JO_ZERO(sum[0]);
    JO_ZERO(sum[1]);
    JO_ZERO(sum[2]);
    JO_ZERO(n);
    for (i = 1; i < JO_3D_FOG_LUT_COLORS; ++i)
    {
        color = colors[i];
        sum[0] += count[i] * JO_COLOR_SATURN_GET_R(color);
        sum[1] += count[i] * JO_COLOR_SATURN_GET_G(color);
        sum[2] += count[i] * JO_COLOR_SATURN_GET_B(color);
        n += count[i];
    }
    if (n == 0)
        return (0);
    return (JO_COLOR_SATURN_RGB(sum[0] / n, sum[1] / n, sum[2] / n));
}

/** @brief Mean color of the texture of a polygon for the fog (computed the first time: the texture is read in the VRAM)
 *  @param a Attribute of the polygon (a texture of RGB or of 16 colors with a table)
 *  @return The color (with the light of the copy of its table, see jo_3d_lit_lut_color())
 */
static unsigned short                       jo_3d_fog_texture_color(const jo_3d_polygon_attribute * const a)
{
    unsigned short                          color;
    int                                     id;

    id = a->texture_id;
    if (__jo_sprite_mean_color[id] != 0)
        return (jo_3d_sliver_color(a));
    if (__jo_3d_fog_mean_colors == JO_NULL)
        return (JO_COLOR_SATURN_RGB(JO_3D_LIGHT_NEUTRAL_LEVEL, JO_3D_LIGHT_NEUTRAL_LEVEL, JO_3D_LIGHT_NEUTRAL_LEVEL));
    color = __jo_3d_fog_mean_colors[id];
    if (color == 0)
    {
        if ((a->draw_mode & JO_VDP1_COLOR_MODE_MASK) == JO_VDP1_COLOR_MODE_RGB)
            color = jo_3d_mean_color((const jo_color *)(JO_VDP1_VRAM + JO_MULT_BY_8(__jo_sprite_def[id].adr)),
                                     __jo_sprite_def[id].width * __jo_sprite_def[id].height);
        else
            color = jo_3d_lut_mean_color(id, __jo_sprite_lut[id] != 0 ? __jo_sprite_lut[id] : a->color);
        // (all transparent: black, not computed again)
        if (color == 0)
            color = JO_COLOR_SATURN_MSB;
        __jo_3d_fog_mean_colors[id] = color;
    }
    return (jo_3d_lit_lut_color(a, color));
}

void                                        __jo_3d_fog_forget_texture(const int sprite_id)
{
    if (__jo_3d_fog_mean_colors != JO_NULL && sprite_id >= 0 && sprite_id < JO_MAX_SPRITE)
        __jo_3d_fog_mean_colors[sprite_id] = 0;
}

/** @brief A color that goes toward the color of the fog (see jo_3d_fog_blend_at()): the red in the high half and the blue in
 *  the low half (2 components with one product), the green */
typedef struct
{
    unsigned int                            red_blue;       // The color without fog x JO_3D_FOG_OPAQUE, and the rounding
    unsigned int                            green;
    int                                     red_blue_step;  // To the color of the fog
    int                                     green_step;
}                                           jo_3d_fog_blend;

/** @brief The red and the blue of jo_3d_fog_blend: a color, its rounding (1 / 2) */
# define JO_3D_FOG_RED_BLUE(R, B)           (((unsigned int)(R) << 16) | (unsigned int)(B))
# define JO_3D_FOG_HALF                     JO_DIV_BY_2(JO_3D_FOG_OPAQUE)
# define JO_3D_FOG_RED_BLUE_MASK            JO_3D_FOG_RED_BLUE(JO_3D_RGB_COMPONENT_MASK, JO_3D_RGB_COMPONENT_MASK)

/** @brief Prepare the way of a lit color toward the fog
 *  @param blend Output
 *  @param material Color
 *  @param light Its gouraud color
 *  @param color Color of the fog
 */
static  __jo_force_inline void              jo_3d_fog_prepare(jo_3d_fog_blend * const blend, const unsigned int material,
                                                              const unsigned int light, const unsigned int color)
{
    const int                               red = jo_3d_light_clamp[JO_COLOR_SATURN_GET_R(material) + JO_COLOR_SATURN_GET_R(light)];
    const int                               green = jo_3d_light_clamp[JO_COLOR_SATURN_GET_G(material) + JO_COLOR_SATURN_GET_G(light)];
    const int                               blue = jo_3d_light_clamp[JO_COLOR_SATURN_GET_B(material) + JO_COLOR_SATURN_GET_B(light)];

    blend->red_blue = JO_MULT_BY_256(JO_3D_FOG_RED_BLUE(red, blue)) + JO_3D_FOG_RED_BLUE(JO_3D_FOG_HALF, JO_3D_FOG_HALF);
    blend->green = JO_MULT_BY_256((unsigned int)green) + JO_3D_FOG_HALF;
    blend->red_blue_step = JO_MULT_BY_65536((int)JO_COLOR_SATURN_GET_R(color) - red) + ((int)JO_COLOR_SATURN_GET_B(color) - blue);
    blend->green_step = (int)JO_COLOR_SATURN_GET_G(color) - green;
}

/** @brief The colors of the 4 vertices of a polygon in the fog
 *  @param blend One color for the 4 vertices, or one for each
 *  @param step 0: one color, 1: one for each
 *  @param f Fog factors
 *  @param red_blue Output (see JO_3D_FOG_RED_BLUE())
 *  @param green Output
 *  @remarks The sums stay positive in each half: no carry from the blue to the red
 */
static  __jo_force_inline void              jo_3d_fog_blend_at(const jo_3d_fog_blend *blend, const int step, const int * const f,
                                                               unsigned int * const red_blue, unsigned int * const green)
{
    int                                     i;

    for (JO_ZERO(i); i < JO_3D_FOG_VERTICES; ++i, blend += step)
    {
        red_blue[i] = JO_DIV_BY_256(blend->red_blue + (unsigned int)(blend->red_blue_step * f[i])) & JO_3D_FOG_RED_BLUE_MASK;
        green[i] = JO_DIV_BY_256(blend->green + (unsigned int)(blend->green_step * f[i]));
    }
}

/** @brief Check if all the vertices of a polygon are beyond the end of the fog (dropped, see jo_3d_set_fog_culling())
 *  @param fog Fog
 *  @return true if the polygon is not drawn
 */
static  __jo_force_inline bool              jo_3d_fog_culled(const jo_3d_fog * const fog, const jo_3d_vertex * const v0,
                                                             const jo_3d_vertex * const v1, const jo_3d_vertex * const v2,
                                                             const jo_3d_vertex * const v3)
{
    return (fog->enabled && fog->cull && JO_MIN(JO_MIN(v0->zc, v1->zc), JO_MIN(v2->zc, v3->zc)) >= fog->end);
}

/** @brief Fog of a command written by jo_3d_emit_polygon() or jo_3d_emit_part() (its light done)
 *  @param ctx CPU
 *  @param words The command
 *  @param v Its 4 vertices, in the order of the command
 *  @param a Attribute of the polygon
 *  @remarks The color of a vertex: L = M + G - 16 (M the color of the polygon, or the mean color of its texture; G its
 *           gouraud color: the light, the table of the polygon or of its part), toward the fog color F: T = L + (F - L) f.
 *           A textured polygon: its gouraud color 16 + T - M (the texture itself can't change: its pixels go toward the fog
 *           by the same amount as its mean color). An untextured polygon: its color becomes the mean of the 4 T (exact),
 *           its gouraud colors 16 + T - that mean (the gouraud shading adds -16 to +15 only: the mean is in the color)
 *  @remarks Out of tables of the fog: the same fog for the 4 vertices, the grey of the tables of the light
 */
static __attribute__((noinline)) void       jo_3d_apply_fog(jo_3d_cpu_context * const ctx, jo_3d_command_word * const words,
                                                            const jo_3d_vertex * const * const v, const jo_3d_polygon_attribute * const a)
{
    const jo_3d_fog                         *fog;
    jo_3d_fog_blend                         blend[JO_3D_FOG_VERTICES];
    unsigned short                          base[JO_3D_FOG_VERTICES];
    int                                     f[JO_3D_FOG_VERTICES];
    unsigned int                            red_blue[JO_3D_FOG_VERTICES];
    unsigned int                            green[JO_3D_FOG_VERTICES];
    const unsigned char                     *clamp_red;
    const unsigned char                     *clamp_green;
    const unsigned char                     *clamp_blue;
    unsigned int                            ctrl;
    unsigned int                            pmod;
    unsigned int                            color;
    unsigned int                            surface;
    unsigned int                            grda;
    unsigned int                            mode;
    unsigned int                            light_table;
    unsigned int                            packed[JO_3D_FOG_VERTICES];
    volatile unsigned int                   *table;
    bool                                    textured;
    bool                                    same;
    int                                     index;
    int                                     level;
    int                                     i;

    fog = ctx->fog;
    for (JO_ZERO(i); i < JO_3D_FOG_VERTICES; ++i)
        f[i] = jo_3d_fog_factor(fog, JO_3D_VERTEX_Z(v[i]));
    if ((f[0] | f[1] | f[2] | f[3]) == 0)
        return;
    ctrl = words[0] >> 16;
    pmod = words[1] >> 16;
    color = words[1] & 0xFFFF;
    grda = words[7] >> 16;
    mode = pmod & JO_VDP1_COLOR_CALC_MASK;
    textured = (ctrl & ~JO_VDP1_DIRECTION_FLIP_MASK) == JO_VDP1_CMD_DISTORTED_SPRITE;
    // (the gouraud shading needs an RGB frame buffer; the shadow is not shaded (1 + gouraud is prohibited); a palette
    // color or texture is not shaded)
    if (__jo_screen.hires || mode == JO_VDP1_COLOR_CALC_SHADOW)
        return;
    if (textured ? ((pmod & JO_VDP1_COLOR_MODE_MASK) != JO_VDP1_COLOR_MODE_RGB && (pmod & JO_VDP1_COLOR_MODE_MASK) != JO_VDP1_COLOR_MODE_16_LOOKUP) :
                   !(color & JO_COLOR_SATURN_MSB))
        return;
    // (half luminance and half transparency kept with the gouraud shading: 6 and 7, see jo_3d_apply_light())
    mode &= JO_VDP1_COLOR_CALC_HALF_TRANSPARENT;
    if (mode == JO_VDP1_COLOR_CALC_SHADOW)
        JO_ZERO(mode);
    pmod &= ~JO_VDP1_COLOR_CALC_MASK;
    // All the vertices in the fog: an untextured polygon of the fog color (an opaque texture too: no texture read)
    if ((f[0] & f[1] & f[2] & f[3]) == JO_3D_FOG_OPAQUE && (!textured || (pmod & JO_VDP1_TRANSPARENT_PIXEL_DISABLE)))
    {
        pmod = (pmod & ~JO_VDP1_COLOR_MODE_MASK) | JO_VDP1_COLOR_MODE_RGB | JO_VDP1_END_CODE_DISABLE | JO_VDP1_TRANSPARENT_PIXEL_DISABLE | mode;
        words[0] = (unsigned int)JO_VDP1_CMD_POLYGON << 16;
        words[1] = (pmod << 16) | fog->color;
        words[2] = 0;
        words[7] = 0;
        return;
    }
    // The gouraud colors before the fog: the light (the same level on the 4 vertices), a table, or none
    light_table = JO_DIV_BY_8(JO_VDP1_LIGHT_TABLE_OFFSET);
    same = true;
    base[0] = (unsigned short)JO_COLOR_SATURN_RGB(JO_3D_LIGHT_NEUTRAL_LEVEL, JO_3D_LIGHT_NEUTRAL_LEVEL, JO_3D_LIGHT_NEUTRAL_LEVEL);
    if (((words[1] >> 16) & JO_VDP1_COLOR_CALC_GOURAUD) && grda != 0)
    {
        if (grda >= light_table && grda <= light_table + JO_3D_LIGHT_MAX_LEVEL)
        {
            level = (int)(grda - light_table);
            base[0] = (unsigned short)JO_COLOR_SATURN_RGB(level, level, level);
        }
        else
        {
            jo_3d_read_gouraud_table((unsigned short)grda, base);
            same = base[0] == base[1] && base[0] == base[2] && base[0] == base[3];
        }
    }
    // (a texture: its mean color; the color of the command stays, the color table of a 16 colors texture)
    surface = textured ? jo_3d_fog_texture_color(a) : color;
    // The colors of the vertices (the usual polygon: the same light at its corners)
    jo_3d_fog_prepare(&blend[0], surface, base[0], fog->color);
    if (same)
        jo_3d_fog_blend_at(blend, 0, f, red_blue, green);
    else
    {
        for (i = 1; i < JO_3D_FOG_VERTICES; ++i)
            jo_3d_fog_prepare(&blend[i], surface, base[i], fog->color);
        jo_3d_fog_blend_at(blend, 1, f, red_blue, green);
    }
    // (an untextured polygon: the mean in its color, rounded)
    if (!textured)
    {
        surface = JO_DIV_BY_4(red_blue[0] + red_blue[1] + red_blue[2] + red_blue[3] +
                              JO_3D_FOG_RED_BLUE(JO_DIV_BY_2(JO_3D_FOG_VERTICES), JO_DIV_BY_2(JO_3D_FOG_VERTICES))) & JO_3D_FOG_RED_BLUE_MASK;
        surface = JO_COLOR_SATURN_RGB(surface >> 16, JO_DIV_BY_4(green[0] + green[1] + green[2] + green[3] + JO_DIV_BY_2(JO_3D_FOG_VERTICES)),
                                      surface & JO_3D_RGB_COMPONENT_MASK);
        color = surface;
    }
    // The gouraud colors: the neutral level + the color in the fog - the color drawn (between 0 and 31: the table of the light)
    clamp_red = jo_3d_light_clamp + JO_MULT_BY_2(JO_3D_LIGHT_NEUTRAL_LEVEL) - JO_COLOR_SATURN_GET_R(surface);
    clamp_green = jo_3d_light_clamp + JO_MULT_BY_2(JO_3D_LIGHT_NEUTRAL_LEVEL) - JO_COLOR_SATURN_GET_G(surface);
    clamp_blue = jo_3d_light_clamp + JO_MULT_BY_2(JO_3D_LIGHT_NEUTRAL_LEVEL) - JO_COLOR_SATURN_GET_B(surface);
    for (JO_ZERO(i); i < JO_3D_FOG_VERTICES; ++i)
        packed[i] = JO_COLOR_SATURN_RGB(clamp_red[red_blue[i] >> 16], clamp_green[green[i]],
                                        clamp_blue[red_blue[i] & JO_3D_RGB_COMPONENT_MASK]) & ~(unsigned int)JO_COLOR_SATURN_MSB;
    if (packed[0] == JO_3D_FOG_NEUTRAL && packed[1] == JO_3D_FOG_NEUTRAL && packed[2] == JO_3D_FOG_NEUTRAL && packed[3] == JO_3D_FOG_NEUTRAL)
    {
        words[1] = ((pmod | mode) << 16) | color;
        words[7] = 0;
        return;
    }
    if ((index = jo_3d_frame_table(ctx->slave, &ctx->fog_table_count, ctx->fog_table_first, __jo_3d_fog_tables_per_frame,
                                   (volatile unsigned int *)JO_CACHE_THROUGH(__jo_3d_fog_tables_used))) >= 0)
    {
        // (2 32 bits writes: an access to the VRAM is slow, the table is 8 bytes aligned)
        grda = __jo_3d_fog_tables + (unsigned int)index;
        table = (volatile unsigned int *)(JO_VDP1_VRAM + JO_MULT_BY_8(grda));
        table[0] = (packed[0] << 16) | packed[1];
        table[1] = (packed[2] << 16) | packed[3];
    }
    else if (!textured)
    {
        // (no table left: the mean color only)
        words[1] = ((pmod | mode) << 16) | color;
        words[7] = 0;
        return;
    }
    else
    {
        // (no table left: the grey of the light tables nearest to the mean of the gouraud colors)
        JO_ZERO(level);
        for (JO_ZERO(i); i < JO_3D_FOG_VERTICES; ++i)
            level += (int)(JO_COLOR_SATURN_GET_R(packed[i]) + JO_COLOR_SATURN_GET_G(packed[i]) + JO_COLOR_SATURN_GET_B(packed[i]));
        grda = light_table + (unsigned int)(level / (JO_3D_FOG_VERTICES * JO_3D_FOG_COMPONENTS));
    }
    words[1] = ((pmod | JO_VDP1_COLOR_CALC_GOURAUD | mode) << 16) | color;
    words[7] = grda << 16;
}

/** @brief Check if the fog reaches an object (a vertex beyond its start): its polygons are drawn by the C loop then
 *  @param ctx CPU (its transformed vertices)
 *  @param count Vertices
 *  @return true if it does
 */
static bool                                 jo_3d_fog_reaches(const jo_3d_cpu_context * const ctx, const unsigned int count)
{
    unsigned int                            i;

    if (!ctx->fog->enabled)
        return (false);
    for (JO_ZERO(i); i < count; ++i)
        if (ctx->vertices[i].zc > ctx->fog->start)
            return (true);
    return (false);
}
#endif

#ifdef JO_COMPILE_WITH_3D_SMOOTH_LIGHT_SUPPORT
/** @brief The light at the vertices of a mesh (see jo_3d_set_mesh_smooth_light()), JO_NULL: none */
static const jo_3d_smooth_light             *jo_3d_smooth_light_of(const jo_3d_polygon_data * const pdata)
{
    int                                     k;

    if (__jo_3d_smooth_light_count == 0)
        return (JO_NULL);
    for (JO_ZERO(k); k < JO_3D_SMOOTH_LIGHT_MESHES; ++k)
        if (__jo_3d_smooth_lights[k].key == pdata)
            return (&__jo_3d_smooth_lights[k]);
    return (JO_NULL);
}

/** @brief Light of a polygon lit by jo_3d_apply_light() at its 4 vertices: a gouraud table of the frame with the level of
 *  each vertex (its normal, see jo_3d_set_mesh_smooth_light()), the color of the polygon unchanged
 *  @param ctx CPU (its object lit at its vertices)
 *  @param cmd The command of the polygon (lit by jo_3d_apply_light())
 *  @param v Its 4 vertices, in the order of the command
 *  @param a Attribute of the polygon
 *  @param light Lighting context of the object (ready)
 *  @remarks The light of jo_3d_apply_light() stays: a matrix without a uniform scale, the palette lighting, a polygon not
 *           lit with gouraud (a shadow, a texture in high resolution), no table left
 */
static __attribute__((noinline)) void       jo_3d_apply_smooth_light(jo_3d_cpu_context * const ctx, jo_vdp1_command * const cmd,
                                                                     const jo_3d_vertex * const * const v,
                                                                     const jo_3d_polygon_attribute * const a,
                                                                     const jo_3d_light_context * const light)
{
    volatile unsigned int                   *table;
    unsigned short                          packed[4];
    unsigned int                            point;
    unsigned int                            grda;
    unsigned int                            i;
    jo_fixed                                d;
    int                                     level[4];
    int                                     index;
    int                                     mode;
    bool                                    textured;

    if (!light->uniform_scale || __jo_3d_palette_light_levels)
        return;
    textured = (a->sort & JO_3D_USE_TEXTURE) != 0;
    mode = cmd->pmod & JO_VDP1_COLOR_CALC_MASK;
    if (textured ? !(mode & JO_VDP1_COLOR_CALC_GOURAUD) : !(a->color & JO_COLOR_SATURN_MSB) || mode == JO_VDP1_COLOR_CALC_SHADOW)
        return;
    for (JO_ZERO(i); i < 4; ++i)
    {
        point = (unsigned int)(v[i] - ctx->vertices);
        if (point >= ctx->smooth->point_count)
            return;
        d = jo_fixed_mult(jo_fixed_dot((const jo_fixed *)&ctx->smooth->normals[point], (const jo_fixed *)&light->light),
                          light->inverse_scale);
        JO_3D_LIGHT_LEVEL(d, a, level[i]);
    }
    if (level[0] == level[1] && level[0] == level[2] && level[0] == level[3])
    {
        // The face normal can fall in a different band even when all vertex normals agree.
        if (textured)
            cmd->grda = JO_DIV_BY_8(JO_VDP1_LIGHT_TABLE_OFFSET) + level[0];
        else
            cmd->colr = jo_3d_lit_rgb(a->color, level[0]);
        return;
    }
    index = jo_3d_frame_table(ctx->slave, &ctx->smooth_table_count, ctx->smooth_table_first, __jo_3d_smooth_tables_per_frame,
                              (volatile unsigned int *)JO_CACHE_THROUGH(__jo_3d_smooth_tables_used));
    if (index < 0)
        return;
    for (JO_ZERO(i); i < 4; ++i)
        packed[i] = (unsigned short)(JO_COLOR_SATURN_RGB(level[i], level[i], level[i]) & ~JO_COLOR_SATURN_MSB);
    // (2 32 bits writes: an access to the VRAM is slow, the table is 8 bytes aligned)
    grda = __jo_3d_smooth_tables + (unsigned int)index;
    table = (volatile unsigned int *)(JO_VDP1_VRAM + JO_MULT_BY_8(grda));
    table[0] = ((unsigned int)packed[0] << 16) | packed[1];
    table[1] = ((unsigned int)packed[2] << 16) | packed[3];
    // (an untextured polygon: its own color, the light in the table; the half transparency or luminance kept, as the light
    // of a textured polygon)
    if (!textured)
    {
        cmd->colr = a->color;
        mode &= JO_VDP1_COLOR_CALC_HALF_TRANSPARENT;
        cmd->pmod = (unsigned short)((cmd->pmod & ~JO_VDP1_COLOR_CALC_MASK) | JO_VDP1_COLOR_CALC_GOURAUD |
                                     (mode >= JO_VDP1_COLOR_CALC_HALF_LUMINANCE ? mode : JO_VDP1_COLOR_CALC_REPLACE));
    }
    cmd->grda = (unsigned short)grda;
}
#endif

/** @brief Add a polygon to the VDP1 command table
 *  @param colors Gouraud colors of the 4 vertices (a gouraud table is allocated), or JO_NULL to use the table of the polygon
 *  @return false if the command table is full
 *  @remarks An untextured polygon is drawn with its vertices rotated by one when the VDP1 draws it faster (see
 *           jo_3d_polygon_rotation_is_faster())
 */
static  __jo_force_inline bool              jo_3d_emit_polygon(jo_3d_cpu_context * const ctx, jo_3d_vertex *v0, jo_3d_vertex *v1, jo_3d_vertex *v2, jo_3d_vertex *v3,
                                                               const unsigned short * const colors,
                                                               const jo_3d_polygon * const p, const jo_3d_polygon_attribute * const a,
                                                               jo_vdp1_command * const commands, unsigned short * const keys,
                                                               const unsigned int reserved, unsigned int * const used, jo_3d_light_context * const light)
{
    jo_3d_vertex                            *tmp;
    jo_fixed                                key;
    int                                     sort_key;
    jo_vdp1_command                         *cmd;
    unsigned int                            function;
    int                                     cross;
    int                                     tri;
    bool                                    mirrored;
    unsigned int                            rotation;
    jo_texture_definition                   *texture;
    volatile unsigned int                   *table;
    int                                     index;
    jo_3d_command_word                      *words;
    unsigned int                            ctrl;
    unsigned int                            pmod;
    unsigned int                            grda;
    unsigned int                            texture_words;
    unsigned int                            color;
    int                                     x0;
    int                                     y0;
    int                                     x1;
    int                                     y1;
    int                                     x2;
    int                                     y2;
    int                                     x3;
    int                                     y3;

    x0 = JO_3D_VERTEX_X(v0);
    y0 = JO_3D_VERTEX_Y(v0);
    x1 = JO_3D_VERTEX_X(v1);
    y1 = JO_3D_VERTEX_Y(v1);
    x2 = JO_3D_VERTEX_X(v2);
    y2 = JO_3D_VERTEX_Y(v2);
    x3 = JO_3D_VERTEX_X(v3);
    y3 = JO_3D_VERTEX_Y(v3);
    // Facing (screen space winding): front faces are clockwise.
    // Cross product of the diagonals: twice the signed area of the whole quad (also valid for a triangle: v3 = v2).
    // Unlike the area of the first triangle, it is right for a non planar quad seen at a grazing angle.
    cross = (x2 - x0) * (y3 - y1) - (x3 - x1) * (y2 - y0);
    // A reflected view (a mirror): the winding of the front faces is reversed
    if (ctx->mirror)
        cross = -cross;
    mirrored = false;
    // (a single plane quad is skipped when its 2 triangles face away: a quad of the ground is not flat, seen at a grazing angle
    // one of its triangles can face the camera, see __jo_3d_polygon_loop(). The area of the quad is the sum of the areas of
    // the triangles 0 1 2 and 0 2 3)
    if (cross < 0 && a->plane == JO_3D_SINGLE_PLANE)
    {
        tri = (x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0);
        if (ctx->mirror)
            tri = -tri;
        if (tri >= 0 || cross >= tri)
            cross = 0;
    }
    if (cross < 0)
    {
        if (a->plane == JO_3D_SINGLE_PLANE)
            return (true);
        // Back face of a dual plane polygon: mirror the vertex order
        mirrored = true;
        tmp = v0;
        v0 = v1;
        v1 = tmp;
        tmp = v2;
        v2 = v3;
        v3 = tmp;
        cross = x0;
        x0 = x1;
        x1 = cross;
        cross = y0;
        y0 = y1;
        y1 = cross;
        cross = x2;
        x2 = x3;
        x3 = cross;
        cross = y2;
        y2 = y3;
        y3 = cross;
    }
#ifdef JO_COMPILE_WITH_3D_FOG_SUPPORT
    // Beyond the end of the fog: not drawn (see jo_3d_set_fog_culling())
    if (jo_3d_fog_culled(ctx->fog, v0, v1, v2, v3))
        return (true);
#endif
    // (the outcodes in the low bits of the depths are removed from the key)
    switch (ctx->forced_key >= 0 ? JO_3D_SORT_MASK + 1 : (a->sort & JO_3D_SORT_MASK))
    {
        case JO_3D_SORT_MIN:
            key = JO_MIN(JO_MIN(v0->zc, v1->zc), JO_MIN(v2->zc, v3->zc)) & ~JO_3D_CODE_MASK;
            break;
        case JO_3D_SORT_MAX:
            key = JO_MAX(JO_MAX(v0->zc, v1->zc), JO_MAX(v2->zc, v3->zc)) & ~JO_3D_CODE_MASK;
            break;
        case JO_3D_SORT_PREVIOUS:
            key = ctx->previous_polygon_z;
            break;
        case JO_3D_SORT_MASK + 1:
            key = ctx->forced_key;
            break;
        default:
            key = (JO_DIV_BY_4(v0->zc) + JO_DIV_BY_4(v1->zc) + JO_DIV_BY_4(v2->zc) + JO_DIV_BY_4(v3->zc)) & ~JO_3D_CODE_MASK;
            break;
    }
    // A polygon that crosses the near plane (a side of a vehicle next to the camera): its points behind the camera have
    // negative depths. Sorted with them (JO_3D_SORT_MIN), it was drawn over the weapon of the player (in front of the
    // camera): the key is the near plane at least
    if (key < *ctx->near_z)
        key = *ctx->near_z;
    ctx->previous_polygon_z = key;
    if (*used >= reserved)
    {
        // The command table is full (__jo_vdp1_add_command() reports the error, the slave CPU drops the polygons)
        if (!ctx->slave)
        {
            __jo_vdp1_commit_commands(*used);
            __jo_vdp1_add_command(key);
        }
        return (false);
    }
    // Sort key with the depth bias of the CPU (see __jo_vdp1_sort_key())
    sort_key = JO_FIXED_TO_INT(key) + *ctx->depth_bias;
    // The front layer (a rear-view mirror): in front of all the other polygons, sorted among themselves
    if (ctx->front_shift >= 0)
    {
        // (a shift by a variable count of bits is a loop of libgcc (___ashrsi3) on the SH-2: the high word of a product by
        // 2^(32 - shift) instead, the same value for a positive key)
        sort_key = JO_MAX(JO_FIXED_TO_INT(key), 0);
        if (ctx->front_shift > 0)
            sort_key = (int)(((unsigned long long)(unsigned int)sort_key * __jo_3d_pow2_32[ctx->front_shift & 31]) >> 32);
        ++sort_key;
    }
    keys[*used] = sort_key < 0 ? 0 : (sort_key > JO_VDP1_MAX_KEY ? JO_VDP1_MAX_KEY : (unsigned short)sort_key);
    cmd = &commands[(*used)++];
    ++*ctx->displayed_polygon_count;
    function = a->direction & JO_VDP1_DIRECTION_FUNCTION_MASK;
    pmod = a->draw_mode | ctx->clip_mode;
    if (a->sort & JO_3D_USE_TEXTURE)
        pmod |= __jo_3d_high_speed_shrink;
    // (the pre-clipping disabled for a polygon inside of the screen, see jo_3d_pre_clipping(): a window without clipping,
    // the system clipping area. The sign bits of the packed positions (x, y) and of the packed distances to the right and
    // bottom sides: a borrow of y into x only comes with a y out of the area, found by its own sign. The test of the 8
    // coordinates cost 1 microsecond per polygon to the environment map demo, all its polygons in the C code)
    if (ctx->clip_mode == 0)
    {
        const unsigned int                  area = ((unsigned int)__jo_vdp1_system_clip_right << 16) | (unsigned short)__jo_vdp1_system_clip_bottom;
        const unsigned int                  p0 = (unsigned int)v0->xy;
        const unsigned int                  p1 = (unsigned int)v1->xy;
        const unsigned int                  p2 = (unsigned int)v2->xy;
        const unsigned int                  p3 = (unsigned int)v3->xy;

        if (((p0 | p1 | p2 | p3 | (area - p0) | (area - p1) | (area - p2) | (area - p3)) & 0x80008000u) == 0)
            pmod |= JO_VDP1_PRE_CLIPPING_DISABLE;
    }
    // Gouraud shading alone or with half luminance / half transparency (modes 4, 6 and 7)
    grda = (pmod & JO_VDP1_COLOR_CALC_GOURAUD) ? (a->gouraud_table != 0 ? (unsigned short)(a->gouraud_table + ctx->gouraud_offset) : 0) : 0;
    // An untextured polygon: its vertices rotated by one when the VDP1 draws it with fewer lines (0: not rotated, 1: B C D A)
    JO_ZERO(rotation);
    if (!(a->sort & JO_3D_USE_TEXTURE) && function != JO_VDP1_FUNCTION_POLYLINE && function != JO_VDP1_FUNCTION_LINE &&
        jo_3d_polygon_rotation_is_faster(x0, y0, x1, y1, x2, y2, x3, y3))
        rotation = 1;
    // Part of a clipped polygon: gouraud table of the part (the colors follow the vertices when they are mirrored or rotated)
    if (colors != JO_NULL && (index = jo_3d_clip_table(ctx)) >= 0)
    {
        unsigned short                      vertex_colors[4];

        vertex_colors[0] = colors[mirrored ? 1 : 0];
        vertex_colors[1] = colors[mirrored ? 0 : 1];
        vertex_colors[2] = colors[mirrored ? 3 : 2];
        vertex_colors[3] = colors[mirrored ? 2 : 3];
        // (2 32 bits writes: an access to the VRAM is slow, the table is 8 bytes aligned)
        table = (volatile unsigned int *)(JO_VDP1_VRAM + JO_VDP1_CLIP_GOURAUD_TABLE_OFFSET + JO_MULT_BY_8(index));
        table[0] = ((unsigned int)vertex_colors[rotation] << 16) | vertex_colors[rotation + 1];
        table[1] = ((unsigned int)vertex_colors[rotation + 2] << 16) | vertex_colors[(rotation + 3) & 3];
        grda = JO_DIV_BY_8(JO_VDP1_CLIP_GOURAUD_TABLE_OFFSET) + index;
    }
    // The table of the polygon (its colors in the order of its vertices): not rotated
    else if (pmod & JO_VDP1_COLOR_CALC_GOURAUD)
        JO_ZERO(rotation);
    JO_ZERO(texture_words);
    color = a->color;
    if (ctx->sliver_color != 0)
    {
        // A textured polygon seen as a thin line: a polygon of the mean color of its texture (see jo_3d_emit_sliver(); the
        // color mode of its texture replaced: a polygon with the mode of a 16 colors texture was drawn with a wrong color)
        ctrl = JO_VDP1_CMD_POLYGON;
        color = ctx->sliver_color;
        pmod = (pmod & ~JO_VDP1_COLOR_MODE_MASK) | JO_VDP1_COLOR_MODE_RGB | JO_VDP1_END_CODE_DISABLE | JO_VDP1_TRANSPARENT_PIXEL_DISABLE;
    }
    else if ((a->sort & JO_3D_USE_TEXTURE) && ctx->texture_words != 0)
    {
        // A tile of the texture (a part of a subdivided polygon, see jo_3d_emit_tile())
        ctrl = JO_VDP1_CMD_DISTORTED_SPRITE | (a->direction & JO_VDP1_DIRECTION_FLIP_MASK);
        texture_words = ctx->texture_words;
        if ((a->direction & JO_VDP1_H_FLIP) && __jo_sprite_end_codes[a->texture_id])
            pmod |= JO_VDP1_END_CODE_DISABLE;
    }
    else if (a->sort & JO_3D_USE_TEXTURE)
    {
        // Far away: a smaller copy of the texture (size on the screen: the longest of the 2 edges of each direction)
        texture = &__jo_sprite_def[!(__jo_3d_texture_flags[a->texture_id] & JO_3D_TEXTURE_HAS_MIPMAPS) ? a->texture_id :
                                   jo_3d_mipmap(a->texture_id,
                                                JO_MAX(JO_MAX(JO_ABS(x1 - x0), JO_ABS(y1 - y0)), JO_MAX(JO_ABS(x2 - x3), JO_ABS(y2 - y3))),
                                                JO_MAX(JO_MAX(JO_ABS(x3 - x0), JO_ABS(y3 - y0)), JO_MAX(JO_ABS(x2 - x1), JO_ABS(y2 - y1))))];
        ctrl = JO_VDP1_CMD_DISTORTED_SPRITE | (a->direction & JO_VDP1_DIRECTION_FLIP_MASK);
        texture_words = ((unsigned int)texture->adr << 16) | texture->size;
        // The VDP1 reads the lines of a texture flipped horizontally from their end: it would stop at the end codes
        if ((a->direction & JO_VDP1_H_FLIP) && __jo_sprite_end_codes[a->texture_id])
            pmod |= JO_VDP1_END_CODE_DISABLE;
    }
    else if (function == JO_VDP1_FUNCTION_POLYLINE)
        ctrl = JO_VDP1_CMD_POLYLINE;
    else if (function == JO_VDP1_FUNCTION_LINE)
        ctrl = JO_VDP1_CMD_LINE;
    else
        ctrl = JO_VDP1_CMD_POLYGON;
    // 8 stores of 32 bits instead of 16 stores of 16 bits (the cache writes through: each store is a bus access)
    words = (jo_3d_command_word *)cmd;
    words[0] = (unsigned int)ctrl << 16;
    words[1] = ((unsigned int)pmod << 16) | color;
    words[2] = texture_words;
    if (rotation)
    {
        words[3] = (unsigned int)v1->xy;
        words[4] = (unsigned int)v2->xy;
        words[5] = (unsigned int)v3->xy;
        words[6] = (unsigned int)v0->xy;
    }
    else
    {
        words[3] = (unsigned int)v0->xy;
        words[4] = (unsigned int)v1->xy;
        words[5] = (unsigned int)v2->xy;
        words[6] = (unsigned int)v3->xy;
    }
    words[7] = (unsigned int)grda << 16;
#ifdef JO_COMPILE_WITH_PROFILER_SUPPORT
    if (__jo_profile_pixels)
    {
        // The pixels the VDP1 draws: about max(|AD|, |BC|) lines of max(|AB|, |DC|) pixels, at least the texture
        int                                 lines;
        int                                 width;

        lines = JO_MAX(JO_MAX(JO_ABS(x3 - x0), JO_ABS(y3 - y0)), JO_MAX(JO_ABS(x2 - x1), JO_ABS(y2 - y1)));
        width = JO_MAX(JO_MAX(JO_ABS(x1 - x0), JO_ABS(y1 - y0)), JO_MAX(JO_ABS(x2 - x3), JO_ABS(y2 - y3)));
        ctx->pixels += (JO_MAX(lines, (int)(texture_words & 0xFF)) + 1) * (JO_MAX(width, (int)JO_MULT_BY_8((texture_words >> 8) & 0x3F)) + 1);
    }
#endif
    if (jo_3d_is_lit(a))
    {
        jo_profile_begin(JO_PROFILE_3D_LIGHT);
        jo_3d_apply_light(cmd, light, p, a);
#ifdef JO_COMPILE_WITH_3D_SMOOTH_LIGHT_SUPPORT
        if (ctx->smooth != JO_NULL)
        {
            const jo_3d_vertex              *corners[4];

            // (the vertices in the order of the command: rotated by one, see jo_3d_polygon_rotation_is_faster())
            corners[0] = rotation ? v1 : v0;
            corners[1] = rotation ? v2 : v1;
            corners[2] = rotation ? v3 : v2;
            corners[3] = rotation ? v0 : v3;
            jo_3d_apply_smooth_light(ctx, cmd, corners, a, light);
        }
#endif
        jo_profile_end(JO_PROFILE_3D_LIGHT);
    }
#ifdef JO_COMPILE_WITH_3D_FOG_SUPPORT
    if (ctx->fog->enabled)
    {
        const jo_3d_vertex                  *order[4];

        // (the vertices in the order of the command: rotated by one, see jo_3d_polygon_rotation_is_faster())
        order[0] = rotation ? v1 : v0;
        order[1] = rotation ? v2 : v1;
        order[2] = rotation ? v3 : v2;
        order[3] = rotation ? v0 : v3;
        jo_3d_apply_fog(ctx, words, order, a);
    }
#endif
#ifdef JO_PC
    cmd->reserved = (unsigned short)__jo_pc_polygon(rotation ? v1 : v0, rotation ? v2 : v1, rotation ? v3 : v2, rotation ? v0 : v3);
#endif
    return (true);
}

/** @brief jo_3d_emit_polygon() not inlined: all its callers (the parts of the polygons drawn in parts and of the clipped
 *  polygons, the near tiles, the general path). Each copy of it is about 2.3 KB of code: inlined in the parts of the
 *  subdivided polygons (4 copies, 11 KB) the work RAM of a big game overflowed, and a scene was 0.3 ms slower on the
 *  master CPU (the cache of the CPU is 4 KB) */
static __attribute__((noinline)) bool       jo_3d_emit_polygon_call(jo_3d_cpu_context * const ctx, jo_3d_vertex *v0, jo_3d_vertex *v1,
                                                                    jo_3d_vertex *v2, jo_3d_vertex *v3, const unsigned short * const colors,
                                                                    const jo_3d_polygon * const p, const jo_3d_polygon_attribute * const a,
                                                                    jo_vdp1_command * const commands, unsigned short * const keys,
                                                                    const unsigned int reserved, unsigned int * const used,
                                                                    jo_3d_light_context * const light)
{
    return (jo_3d_emit_polygon(ctx, v0, v1, v2, v3, colors, p, a, commands, keys, reserved, used, light));
}

/** @brief Vertex order of a triangle drawn by the VDP1 as a quad (the last vertex is repeated)
 *  @param v Vertices
 *  @param a First vertex (clockwise)
 *  @param b Second vertex
 *  @param c Third vertex
 *  @param idx Vertex order (output)
 *  @remarks The VDP1 draws lines from the edge A-D to the edge B-C, about max(A-D, B-C) lines as long as A-B: the
 *  shortest edge is used as A-B (the quad A, B, C, C costs about longest edge x shortest edge / 2 pixels)
 */
static void                                 jo_3d_triangle_order(const jo_3d_vertex * const v, const int a, const int b, const int c, int idx[4])
{
    int                                     ab;
    int                                     bc;
    int                                     ca;

    // Manhattan lengths are enough to compare the edges
    ab = JO_ABS(JO_3D_VERTEX_X(&v[b]) - JO_3D_VERTEX_X(&v[a])) + JO_ABS(JO_3D_VERTEX_Y(&v[b]) - JO_3D_VERTEX_Y(&v[a]));
    bc = JO_ABS(JO_3D_VERTEX_X(&v[c]) - JO_3D_VERTEX_X(&v[b])) + JO_ABS(JO_3D_VERTEX_Y(&v[c]) - JO_3D_VERTEX_Y(&v[b]));
    ca = JO_ABS(JO_3D_VERTEX_X(&v[a]) - JO_3D_VERTEX_X(&v[c])) + JO_ABS(JO_3D_VERTEX_Y(&v[a]) - JO_3D_VERTEX_Y(&v[c]));
    // Rotation of (a, b, c): the winding doesn't change
    if (ab <= bc && ab <= ca)
    {
        idx[0] = a;
        idx[1] = b;
        idx[2] = c;
    }
    else if (bc <= ca)
    {
        idx[0] = b;
        idx[1] = c;
        idx[2] = a;
    }
    else
    {
        idx[0] = c;
        idx[1] = a;
        idx[2] = b;
    }
    idx[3] = idx[2];
}

/** @brief Check if the color of a polygon depends on the frame buffer under it (half transparency, with or without the
 *  gouraud shading; shadow): its parts must not overlap, the overlap would be seen
 *  @param draw_mode Draw mode (CMDPMOD)
 */
static  __jo_force_inline bool              jo_3d_reads_frame_buffer(const unsigned int draw_mode)
{
    unsigned int                            mode;

    mode = draw_mode & JO_VDP1_COLOR_CALC_MASK;
    return (mode == JO_VDP1_COLOR_CALC_SHADOW || (mode & JO_VDP1_COLOR_CALC_HALF_TRANSPARENT) == JO_VDP1_COLOR_CALC_HALF_TRANSPARENT);
}

/** @brief Turn the vertices of a clipped textured polygon so that its first vertex is the one of the corner A of the texture
 *  (u = 0, v = 0): the VDP1 maps the top left of the texture on the first vertex of a part. The clipping starts the polygon
 *  at any vertex: the texture of a picture near the camera (clipped by the edges of the screen) turned by 90 degrees
 *  @param clipped Vertices (u and v: their position in the original polygon)
 *  @param n Vertex count (4 or more)
 *  @remarks 4 vertices: the turn that puts the 4 vertices nearest to the 4 corners A, B, C, D. More: the vertex nearest to A
 *  first (the parts of the fan map the whole texture: their orientation is the one of the polygon)
 */
static void                                 jo_3d_orient_clipped_polygon(jo_3d_clip_vertex * const clipped, const int n)
{
    static const jo_fixed                   corner_u[4] = {0, JO_FIXED_1, JO_FIXED_1, 0};
    static const jo_fixed                   corner_v[4] = {0, 0, JO_FIXED_1, JO_FIXED_1};
    jo_3d_clip_vertex                       turned[JO_3D_CLIP_MAX_VERTICES];
    jo_fixed                                cost;
    jo_fixed                                best_cost;
    int                                     best;
    int                                     r;
    register int                            i;

    best = 0;
    best_cost = JO_FIXED_MAX;
    for (JO_ZERO(r); r < n; ++r)
    {
        if (n == 4)
            for (JO_ZERO(cost), JO_ZERO(i); i < 4; ++i)
                cost += JO_ABS(clipped[(r + i) & 3].u - corner_u[i]) + JO_ABS(clipped[(r + i) & 3].v - corner_v[i]);
        else
            cost = JO_ABS(clipped[r].u) + JO_ABS(clipped[r].v);
        if (cost < best_cost)
        {
            best_cost = cost;
            best = r;
        }
    }
    if (best == 0)
        return;
    for (JO_ZERO(i); i < n; ++i)
        turned[i] = clipped[best + i < n ? best + i : best + i - n];
    for (JO_ZERO(i); i < n; ++i)
        clipped[i] = turned[i];
}

/** @brief Place of a point of a clipped triangle in the quad A B C C drawn by the VDP1, along its line (for its gouraud colors,
 *  see jo_3d_emit_clipped_polygon()). The clipping interpolates the (u, v) of the corners A (0, 0), B (1, 0) and C (1, 1)
 *  along the edges: u = b + c and v = c for the point b B + c C + (1 - b - c) A. The VDP1 draws the lines of the quad from
 *  the edge A-D (A-C) to the edge B-C: the point is at b / (1 - c) of its line
 *  @param u Position of the point given by the clipping
 *  @param v Position of the point given by the clipping (from the edge A-B to C)
 *  @return Position along the line of the VDP1 (0: the edge A-C, 1: the edge B-C)
 */
static  __jo_force_inline jo_fixed          jo_3d_triangle_u(const jo_fixed u, const jo_fixed v)
{
    // (C itself: its color, see jo_3d_gouraud_color())
    if (v >= JO_FIXED_1)
        return (JO_FIXED_1);
    if (u <= v)
        return (0);
    return (jo_fixed_div(u - v, JO_FIXED_1 - v));
}

/** @brief Draw a polygon that crosses the near plane or goes far outside of the screen: it is clipped, then drawn in parts of 4 vertices
 *  @param view View space positions of the vertices (JO_NULL: vertices of the CPU)
 *  @param corner_colors Gouraud colors of the 4 vertices, JO_NULL: the gouraud table of the polygon
 *  @return false if the command table is full
 */
static bool                                 jo_3d_emit_clipped_polygon(jo_3d_cpu_context * const ctx, jo_3d_vertex * const v[4],
                                                                       const jo_fixed (* const view)[3], const unsigned int codes,
                                                                       const jo_fixed near_z,
                                                                       const jo_vdp1_window * const w, const int right, const int bottom,
                                                                       const jo_3d_polygon * const p, const jo_3d_polygon_attribute * const a,
                                                                       const unsigned short * const corner_colors,
                                                                       jo_vdp1_command * const commands, unsigned short * const keys,
                                                                       const unsigned int reserved, unsigned int * const used,
                                                                       jo_3d_light_context * const light, jo_3d_clip_context * const context)
{
    register int                            i;
    int                                     n;
    int                                     first;
    jo_3d_clip_vertex                       clipped[JO_3D_CLIP_MAX_VERTICES];
    jo_3d_vertex                            screen[JO_3D_CLIP_MAX_VERTICES];
    unsigned short                          table[4];
    unsigned short                          colors[JO_3D_CLIP_MAX_VERTICES];
    unsigned short                          part[4];
    bool                                    gouraud;
    unsigned int                            all;
    int                                     idx[4];
    int                                     k;

    n = jo_3d_clip_polygon(ctx, v, view, codes, near_z, w, right, bottom, context, clipped);
    if (n == 0)
        return (true);
    // (a texture: its top left corner on the first vertex)
    if ((a->sort & JO_3D_USE_TEXTURE) && n >= 4)
        jo_3d_orient_clipped_polygon(clipped, n);
    // Outside of the screen
    all = ~0u;
    for (JO_ZERO(i); i < n; ++i)
    {
        jo_3d_set_vertex(&screen[i], clipped[i].x, clipped[i].y, clipped[i].z, 0);
        // A corner of the polygon kept by the clipping (projected): its position on the screen as it is, the same as for the
        // polygons next to it (projected again from the view space, it was rounded differently: a line of background
        // between them)
        if ((clipped[i].u == 0 || clipped[i].u == JO_FIXED_1) && (clipped[i].v == 0 || clipped[i].v == JO_FIXED_1))
        {
            k = clipped[i].v == 0 ? (clipped[i].u == 0 ? 0 : 1) : (clipped[i].u == 0 ? 3 : 2);
            if (!(v[k]->zc & (JO_3D_CODE_NEAR | JO_3D_CODE_VIEW)))
                screen[i].xy = v[k]->xy;
        }
        all &= jo_3d_screen_code(JO_3D_VERTEX_X(&screen[i]), JO_3D_VERTEX_Y(&screen[i]), right, bottom, 0);
    }
    if (all & JO_3D_CODE_SCREEN)
        return (true);
    // Gouraud shading interpolated at each vertex
    gouraud = (a->draw_mode & JO_VDP1_COLOR_CALC_GOURAUD) != 0;
    if (gouraud && corner_colors == JO_NULL && ctx->light_detail != JO_NULL && v[3] != v[2])
    {
        // The detail grid supplies every color. No need to read the VDP1 table.
        for (JO_ZERO(i); i < n; ++i)
            colors[i] = jo_3d_light_detail_color(ctx->light_detail, clipped[i].u, clipped[i].v);
    }
    else if (gouraud)
    {
        // The colors of the corners: the gouraud table of the polygon, or the colors of a part of a subdivided polygon
        if (corner_colors != JO_NULL)
            for (JO_ZERO(i); i < 4; ++i)
                table[i] = corner_colors[i];
        else
            jo_3d_read_gouraud_table((unsigned short)(a->gouraud_table + ctx->gouraud_offset), table);
        // The same color for the 4 vertices (flat shading): nothing to interpolate (not a polygon lit in detail: the light
        // of its grid, see jo_3d_light_detail_level())
        if (table[0] == table[1] && table[0] == table[2] && table[0] == table[3])
            for (JO_ZERO(i); i < n; ++i)
                colors[i] = table[0];
        else if (corner_colors == JO_NULL && v[3] == v[2])
            // (a triangle: the VDP1 draws it as A B C C, the colors of a point are the ones of its place in that quad, see
            // jo_3d_triangle_u(); the bilinear colors of (u, v) put some of the color of B on the edge A-C, a seam with the
            // triangle next to it)
            for (JO_ZERO(i); i < n; ++i)
                colors[i] = jo_3d_gouraud_color(table, jo_3d_triangle_u(clipped[i].u, clipped[i].v), clipped[i].v);
        else
            for (JO_ZERO(i); i < n; ++i)
                colors[i] = jo_3d_gouraud_color(table, clipped[i].u, clipped[i].v);
    }
    // Fan: (0, 1, 2, 3), (0, 3, 4, 5), (0, 5, 6, 7)... (the last part can be a triangle)
    for (first = 1; first + 1 < n; first += 2)
    {
        if (first + 2 < n)
        {
            idx[0] = 0;
            idx[1] = first;
            idx[2] = first + 1;
            idx[3] = first + 2;
        }
        else
            jo_3d_triangle_order(screen, 0, first, first + 1, idx);
        if (gouraud)
            for (JO_ZERO(i); i < 4; ++i)
                part[i] = colors[idx[i]];
        // (not grown: its corners kept by the clipping are the ones of the polygons next to it (see above), its new vertices
        // are computed from the same edge by them (see jo_3d_clip_plane()), and its parts share their vertices. Grown by 1
        // pixel, the parts overlapped)
        if (!jo_3d_emit_polygon_call(ctx, &screen[idx[0]], &screen[idx[1]], &screen[idx[2]], &screen[idx[3]],
                                gouraud ? part : JO_NULL, p, a, commands, keys, reserved, used, light))
            return (false);
    }
    // The polygon after this one sorted with it (JO_3D_SORT_PREVIOUS: a picture on a wall) is drawn after all the parts of
    // the fan: the key of the nearest vertex (see jo_3d_emit_subdivided_polygon()). (sorted with the previous one itself: its
    // key kept for the next ones)
    if (ctx->forced_key < 0 && n > 4 && (a->sort & JO_3D_SORT_MASK) != JO_3D_SORT_PREVIOUS)
    {
        k = screen[0].zc;
        for (i = 1; i < n; ++i)
            k = JO_MIN(k, screen[i].zc);
        ctx->previous_polygon_z = JO_MAX(*ctx->near_z, k & ~JO_3D_CODE_MASK);
    }
    return (true);
}

/** @brief Outcode of a point of the view space that is not projected (behind the near plane or very far outside of the
 *  screen): the sides of the screen (the planes through the eye and the edges of the screen) it is outside of, as for a
 *  projected point (see __jo_3d_project_slow()). A part of a subdivided polygon outside of the same side is not drawn: with
 *  JO_3D_CODE_NEAR and JO_3D_CODE_VIEW only, a part beside the screen that crosses the near plane went through all the
 *  clipping to draw nothing
 *  @remarks 64 bits: the point can be very far
 */
static unsigned int                         jo_3d_view_side_code(const jo_fixed x, const jo_fixed y, const jo_fixed z,
                                                                 const jo_vdp1_window * const w, const int right, const int bottom,
                                                                 const jo_fixed pd)
{
    return (jo_3d_side_code(x, y, z, JO_3D_WINDOW_CX(w), JO_3D_WINDOW_CY(w), right, bottom, pd));
}

/** @brief Project points of the view space (see jo_3d_transform_vertices()): the division of the next point is done in the
 *  background while a point is projected
 *  @param v Vertices (output)
 *  @param points View space positions
 *  @param count Point count
 *  @param pd Projection distance (of the CPU that draws)
 *  @remarks The view space position of a point behind the near plane or very far outside is not kept: the caller has it
 */
static void                                 jo_3d_project_points(jo_3d_vertex * const v, const jo_fixed (* const points)[3], const int count,
                                                                 const jo_fixed near_z, const jo_vdp1_window * const w, const int right,
                                                                 const int bottom, const int guard, const jo_fixed pd)
{
    jo_fixed                                k;
    int                                     sx;
    int                                     sy;
    int                                     i;
    int                                     next;

    // (the next point that is projected: its division is started)
    for (next = 0; next < count; ++next)
        if (points[next][2] > near_z && !jo_3d_is_far_outside(points[next][0], points[next][1], points[next][2]))
            break;
    if (next < count)
        jo_fixed_div_start(pd, points[next][2]);
    for (JO_ZERO(i); i < count; ++i)
    {
        if (i != next)
        {
            // Behind the near plane or very far outside of the screen: the caller keeps the view space position (the part is
            // clipped), the sides of the screen it is outside of
            jo_3d_set_vertex(&v[i], 0, 0, points[i][2], (points[i][2] <= near_z ? JO_3D_CODE_NEAR : JO_3D_CODE_GUARD) | JO_3D_CODE_VIEW |
                             jo_3d_view_side_code(points[i][0], points[i][1], points[i][2], w, right, bottom, pd));
            continue;
        }
        k = jo_fixed_div_result();
        for (++next; next < count; ++next)
            if (points[next][2] > near_z && !jo_3d_is_far_outside(points[next][0], points[next][1], points[next][2]))
                break;
        if (next < count)
            jo_fixed_div_start(pd, points[next][2]);
        sx = JO_3D_WINDOW_CX(w) + jo_fixed_mult_to_int(points[i][0], k);
        sy = JO_3D_WINDOW_CY(w) + jo_fixed_mult_to_int(points[i][1], k);
        jo_3d_set_vertex(&v[i], sx, sy, points[i][2], jo_3d_screen_code(sx, sy, right, bottom, guard));
    }
}

/** @brief Check if a polygon on the screen is big and mostly out of the screen (its bounding box: 2048 pixels at least, more
 *  than a third out of the screen)
 *  @return true if it is
 */
static  __jo_force_inline bool              jo_3d_is_mostly_out_of_screen(const int xmin, const int ymin, const int xmax, const int ymax,
                                                                          const int right, const int bottom)
{
    int                                     area;
    int                                     inside_width;
    int                                     inside_height;

    // (the coordinates are 16 bits: no overflow)
    area = (xmax - xmin) * (ymax - ymin);
    if (area < 2048)
        return (false);
    inside_width = JO_MIN(xmax, right) - JO_MAX(xmin, 0);
    inside_height = JO_MIN(ymax, bottom) - JO_MAX(ymin, 0);
    if (inside_width <= 0 || inside_height <= 0)
        return (true);
    return (inside_width * inside_height * 3 < area * 2);
}

/* (defined with the 3D of the slave CPU below: its commands of the frame) */
static unsigned int                         __jo_3d_slave_command_count;

/** @brief VDP1 commands of the frame made by both CPUs so far (the master CPU: its table, the slave CPU: its commands not
 *  added yet, see jo_3d_slave_end()), read without the cache: the budget of the subdivisions is shared by the 2 CPUs (each
 *  one counting only its own commands, they overflowed the table together)
 *  @param ctx The CPU that draws
 *  @param used Its commands so far (see jo_3d_draw_polygons(): the master CPU, the ones of the current object, added to the
 *  frame at its end; the slave CPU, the ones of its job, the current object too)
 *  @remarks With the commands of the current object: a big mesh near the camera (a room, a ground) was cut in parts without
 *  limit, its commands not counted until its end; the table overflowed, the polygons after were not drawn
 */
static  __jo_force_inline int               jo_3d_frame_command_total(const jo_3d_cpu_context * const ctx, const unsigned int used)
{
    return (__jo_vdp1_frame_command_count() + (int)used +
            (ctx->slave ? 0 : (int)*(volatile unsigned int *)JO_CACHE_THROUGH(&__jo_3d_slave_command_count)));
}

/** @brief Check if a polygon is not cut for the perspective: beyond the depth of __jo_3d_subdivision_near, or the commands of
 *  the frame over __jo_3d_subdivision_budget_more (the depth is smaller at the next frame)
 *  @param ctx The CPU that draws
 *  @param used Its commands so far
 *  @param v The 4 corners projected
 */
static  __jo_force_inline bool              jo_3d_subdivision_spent(const jo_3d_cpu_context * const ctx, const unsigned int used,
                                                                    jo_3d_vertex * const v[4])
{
    jo_fixed                                zmin;

    zmin = JO_MIN(JO_MIN(JO_3D_VERTEX_Z(v[0]), JO_3D_VERTEX_Z(v[1])), JO_MIN(JO_3D_VERTEX_Z(v[2]), JO_3D_VERTEX_Z(v[3])));
    if ((unsigned int)zmin > JO_DIV_BY_16((unsigned int)*ctx->projection_distance *
                                          (unsigned int)*(volatile int *)JO_CACHE_THROUGH(&__jo_3d_subdivision_near)))
        return (true);
    if (jo_3d_frame_command_total(ctx, used) <= JO_3D_SUBDIVISION_BUDGET_LEAST +
                                                  *(volatile int *)JO_CACHE_THROUGH(&__jo_3d_subdivision_budget_more))
        return (false);
    *(volatile bool *)JO_CACHE_THROUGH(&__jo_3d_subdivision_refused) = true;
    return (true);
}

#ifdef JO_TEST_PATH_COUNTS
volatile unsigned int                       __jo_3d_sub_reason = 0;
# define JO_SUB_REASON(R)                   (__jo_3d_sub_reason = (R))
#else
# define JO_SUB_REASON(R)
#endif

/** @brief Biggest size on the screen counted by the distortion of the perspective (pixels: no overflow of the product) */
# define JO_3D_SLIDE_SIZE_MAX               (16000)

/** @brief The distortion of the texture of a polygon spread in depth (the VDP1 maps it without perspective): about its size on
 *  the screen x (zmax - zmin) / (zmax + zmin) / 4 pixels (in the middle of the polygon)
 *  @param size Size on the screen (pixels)
 *  @param zmin Nearest depth
 *  @param zmax Farthest depth
 */
static  __jo_force_inline int               jo_3d_slide_error(const int size, const jo_fixed zmin, const jo_fixed zmax)
{
    // (the ratio is less than 1: no overflow)
    return (JO_DIV_BY_4(jo_fixed2int(jo_fixed_mult(jo_int2fixed(JO_MIN(size, JO_3D_SLIDE_SIZE_MAX)),
                                                   jo_fixed_div(JO_DIV_BY_2(zmax - zmin), JO_DIV_BY_2(zmax) + JO_DIV_BY_2(zmin))))));
}

/** @brief Parts along one projected edge (1, 2 or 4). Test both tolerances with the same two SH-2 products.
 *  The low seven bits of each depth are outcodes. Halving the masked depths is exact and keeps their sum in range.
 */
static __jo_force_inline int                jo_3d_edge_level(const jo_3d_vertex * const a, const jo_3d_vertex * const b,
                                                             const int size, const int half_pixels, const int maximum)
{
    const int                               za = JO_DIV_BY_2(JO_3D_VERTEX_Z(a));
    const int                               zb = JO_DIV_BY_2(JO_3D_VERTEX_Z(b));
    const long long                         error = (long long)JO_MIN(size, JO_3D_SLIDE_SIZE_MAX) * JO_ABS(za - zb);
    const long long                         limit = (long long)half_pixels * (za + zb);

    if (za == zb || error <= limit)
        return (1);
    return (maximum == 4 && error > limit * 4 ? 4 : 2);
}

/** @brief Maximum subdivision required by the four edges. Keep a single loop in the 4 KB instruction/data cache. */
static __attribute__((noinline)) int        jo_3d_quad_level(jo_3d_vertex * const v[4], const int half_pixels, const int maximum)
{
    const jo_3d_vertex                      *a;
    const jo_3d_vertex                      *b;
    int                                     size;
    int                                     level;
    int                                     result;
    int                                     i;

    a = v[3];
    result = 0;
    for (JO_ZERO(i); i < 4; ++i, a = b)
    {
        b = v[i];
        size = JO_MAX(JO_ABS(JO_3D_VERTEX_X(a) - JO_3D_VERTEX_X(b)), JO_ABS(JO_3D_VERTEX_Y(a) - JO_3D_VERTEX_Y(b)));
        level = jo_3d_edge_level(a, b, size, half_pixels, maximum);
        if (level == maximum)
            return (level);
        if (level == 2)
            result = 2;
    }
    return (result);
}

/** @brief Check if a textured polygon must be drawn in parts, without the budget of the VDP1 commands (see
 *  jo_3d_subdivision_level()), not a polygon that crosses the near plane: the VDP1 maps the texture without perspective, the error
 *  (pixels, in the middle of the polygon) is about size on the screen x (zmax - zmin) / (zmax + zmin) / 4
 *  @param tiles The tiles of its texture (levels != 0)
 *  @return Parts per side (2 or 4), 0: drawn as one polygon
 */
static  __jo_force_inline int               jo_3d_subdivision_level_unbudgeted(jo_3d_vertex * const v[4], const unsigned int any,
                                                                               const jo_3d_polygon_attribute * const a,
                                                                               const jo_3d_texture_tiles * const tiles)
{
    jo_fixed                                zmin;
    int                                     level;
    int                                     limit;
    int                                     xmin;
    int                                     xmax;
    int                                     ymin;
    int                                     ymax;
    int                                     size;
    int                                     x[4];
    int                                     y[4];
    int                                     k;

    // A polygon that goes very far outside of the screen (beyond the guard band): in parts too, the parts outside are not
    // drawn and the parts cut by the edges of the screen are small (cut as one polygon, each part of the fan got the whole
    // texture: the texture broke along the cuts). A big wall
    // facing the camera 25 units away (no perspective to correct) was cut by the edges of the screen and got its whole
    // texture on the screen (tests/harness/glitch.py, the room)
    // (fewer parts, see jo_3d_set_fewer_parts(): 2 x 2 parts. Clipped by the CPU at the edges of the screen as one polygon,
    // the texture of a polygon near the camera broke: the lines of a road, the facades of a split screen)
    if (any & JO_3D_CODE_GUARD)
        return (*(volatile bool *)JO_CACHE_THROUGH(&__jo_3d_fewer_parts) || JO_3D_TILE_LEVEL_COUNT(tiles) < 2 ? 2 : 4);
    // Size on the screen (the vertices are projected)
    // (each position read once)
    for (k = 0; k < 4; ++k)
    {
        x[k] = JO_3D_VERTEX_X(v[k]);
        y[k] = JO_3D_VERTEX_Y(v[k]);
    }
    xmin = JO_MIN(JO_MIN(x[0], x[1]), JO_MIN(x[2], x[3]));
    xmax = JO_MAX(JO_MAX(x[0], x[1]), JO_MAX(x[2], x[3]));
    ymin = JO_MIN(JO_MIN(y[0], y[1]), JO_MIN(y[2], y[3]));
    ymax = JO_MAX(JO_MAX(y[0], y[1]), JO_MAX(y[2], y[3]));
    // A big half transparent polygon mostly out of the screen: in parts, the parts out of the screen are not drawn (the VDP1
    // spends a lot of time on each half transparent pixel, out of the screen too: it reads the frame buffer)
    // (not with fewer parts, see jo_3d_set_fewer_parts(): the VDP1 draws their pixels out of the screen)
    if (!*(volatile bool *)JO_CACHE_THROUGH(&__jo_3d_fewer_parts) && (any & JO_3D_CODE_SCREEN) &&
        (a->draw_mode & JO_VDP1_COLOR_CALC_HALF_TRANSPARENT) == JO_VDP1_COLOR_CALC_HALF_TRANSPARENT &&
        jo_3d_is_mostly_out_of_screen(xmin, ymin, xmax, ymax, __jo_vdp1_system_clip_right, __jo_vdp1_system_clip_bottom))
        return (JO_3D_TILE_LEVEL_COUNT(tiles) < 2 ? 2 : 4);
    // (fewer parts: not for the perspective of the texture)
    if (*(volatile bool *)JO_CACHE_THROUGH(&__jo_3d_fewer_parts))
        return (0);
    size = JO_MAX(xmax - xmin, ymax - ymin);
    // (the distortion allowed: the one of the texture, else the default)
    limit = jo_3d_cut_limit(tiles);
    if (size < JO_MULT_BY_2(limit))
    {
        JO_SUB_REASON(2);
        return (0);
    }
    zmin = JO_MIN(JO_MIN(JO_3D_VERTEX_Z(v[0]), JO_3D_VERTEX_Z(v[1])), JO_MIN(JO_3D_VERTEX_Z(v[2]), JO_3D_VERTEX_Z(v[3])));
    // (the ground: only next to the camera, where its texture slides the most; farther, the parts cost CPU time for little)
    if (tiles->depth != 0 && zmin > tiles->depth)
    {
        JO_SUB_REASON(3);
        return (0);
    }
#ifdef JO_TEST_PATH_COUNTS
    if (JO_3D_VERTEX_Z(v[0]) == zmin && JO_3D_VERTEX_Z(v[1]) == zmin &&
        JO_3D_VERTEX_Z(v[2]) == zmin && JO_3D_VERTEX_Z(v[3]) == zmin)
    {
        JO_SUB_REASON(4);
        return (0);
    }
#endif
    level = jo_3d_quad_level(v, limit, JO_3D_TILE_LEVEL_COUNT(tiles) >= 2 ? 4 : 2);
    if (level == 0)
    {
        JO_SUB_REASON(5);
    }
    return (level);
}

static  __jo_force_inline int               jo_3d_tile_line_bytes(const jo_texture_definition * const texture);

/** @brief Texture of a polygon drawn in bands: far away, its smaller copy (the size on the screen as in
 *  jo_3d_emit_polygon_call(); the bands of the whole texture drew its full size where its copy was expected)
 *  @return Sprite to use
 */
static int                                  jo_3d_band_texture(jo_3d_vertex * const v[4], const unsigned int any,
                                                               const jo_3d_polygon_attribute * const a)
{
    int                                     x[4];
    int                                     y[4];
    int                                     k;

    if (!(__jo_3d_texture_flags[a->texture_id] & JO_3D_TEXTURE_HAS_MIPMAPS) || (any & (JO_3D_CODE_NEAR | JO_3D_CODE_VIEW)))
        return (a->texture_id);
    for (JO_ZERO(k); k < 4; ++k)
    {
        x[k] = JO_3D_VERTEX_X(v[k]);
        y[k] = JO_3D_VERTEX_Y(v[k]);
    }
    return (jo_3d_mipmap(a->texture_id,
                         JO_MAX(JO_MAX(JO_ABS(x[1] - x[0]), JO_ABS(y[1] - y[0])), JO_MAX(JO_ABS(x[2] - x[3]), JO_ABS(y[2] - y[3]))),
                         JO_MAX(JO_MAX(JO_ABS(x[3] - x[0]), JO_ABS(y[3] - y[0])), JO_MAX(JO_ABS(x[2] - x[1]), JO_ABS(y[2] - y[1])))));
}

/** @brief Most bands of a texture that start each at a line whose address is a multiple of 8 bytes (the unit of the
 *  addresses of the VDP1), up to n
 *  @return Bands (2 or more), 0: none
 */
static int                                  jo_3d_band_aligned(const jo_texture_definition * const texture, int n)
{
    const int                               bytes = texture->height * jo_3d_tile_line_bytes(texture);

    // n is a power of two. Each band must have whole lines and a multiple of 8 bytes.
    while (n >= 2 && ((texture->height & (n - 1)) || (bytes & (8 * n - 1))))
        n /= 2;
    return (n >= 2 ? n : 0);
}

/** @brief The bands of a polygon of a texture without tiles (see jo_3d_set_texture_bands()): the VDP1 maps a texture without
 *  perspective, a polygon spread in depth is drawn in bands of the lines of its texture (along its edges A-D and B-C), each
 *  band projected from its corners in the view space: its distortion along the lines of the texture divided by the count
 *  of the bands. A polygon that crosses the near plane or goes far outside of the screen: the most bands, each one clipped
 *  @return Bands (2, 4, 8 or 16: the error of jo_3d_subdivision_level_unbudgeted() under the limit), 0: drawn as one polygon
 */
static __attribute__((noinline)) int        jo_3d_band_count(jo_3d_vertex * const v[4], const unsigned int any,
                                                             const jo_3d_polygon_attribute * const a,
                                                             const jo_3d_texture_tiles * const tiles)
{
    const jo_texture_definition             *texture;
    jo_fixed                                zmin;
    jo_fixed                                zmax;
    int                                     limit;
    int                                     size;
    int                                     error;
    int                                     n;
    int                                     k;
    int                                     turned;
    int                                     x[4];
    int                                     y[4];

    if (!(tiles->levels & JO_3D_TILES_BANDS) || *(volatile bool *)JO_CACHE_THROUGH(&__jo_3d_fewer_parts))
        return (0);
    // (the bands correct the texture along its lines only: the depth must change more along the edges A-D and B-C than
    // along the lines, else they cost commands for nothing; the other way, the bands of the turned copy)
    zmin = JO_MAX(JO_ABS(JO_3D_VERTEX_Z(v[0]) - JO_3D_VERTEX_Z(v[1])), JO_ABS(JO_3D_VERTEX_Z(v[3]) - JO_3D_VERTEX_Z(v[2])));
    zmax = JO_MAX(JO_ABS(JO_3D_VERTEX_Z(v[0]) - JO_3D_VERTEX_Z(v[3])), JO_ABS(JO_3D_VERTEX_Z(v[1]) - JO_3D_VERTEX_Z(v[2])));
    turned = 0;
    k = jo_3d_band_texture(v, any, a);
    // (far away, the smaller copy of the texture: its bands only, the turned copy is as big as the texture)
    if (zmin > zmax && (tiles->levels & JO_3D_TILES_TURNED) && k == a->texture_id)
    {
        turned = JO_3D_BANDS_TURNED;
        error = zmin;
        zmin = zmax;
        zmax = error;
        texture = &__jo_sprite_def[tiles->sprite[0]];
    }
    else
        texture = &__jo_sprite_def[k];
    // (through the near plane or far outside of the screen: the lines nearly parallel to the near plane, each band cut
    // along its lines, see jo_3d_emit_cells(); bands across it were long quads mostly out of the screen, more pixels
    // than the VDP1 draws in a frame)
    if (any & (JO_3D_CODE_NEAR | JO_3D_CODE_VIEW | JO_3D_CODE_GUARD))
    {
        n = zmax > JO_MULT_BY_2(zmin) ? jo_3d_band_aligned(texture, JO_3D_NEAR_BANDS) : 0;
        return (n != 0 ? n | turned : 0);
    }
    if (zmax <= zmin)
        return (0);
    for (k = 0; k < 4; ++k)
    {
        x[k] = JO_3D_VERTEX_X(v[k]);
        y[k] = JO_3D_VERTEX_Y(v[k]);
    }
    size = JO_MAX(JO_MAX(JO_MAX(x[0], x[1]), JO_MAX(x[2], x[3])) - JO_MIN(JO_MIN(x[0], x[1]), JO_MIN(x[2], x[3])),
                  JO_MAX(JO_MAX(y[0], y[1]), JO_MAX(y[2], y[3])) - JO_MIN(JO_MIN(y[0], y[1]), JO_MIN(y[2], y[3])));
    limit = JO_DIV_BY_2(jo_3d_cut_limit(tiles) + 1);
    if (size < JO_MULT_BY_4(limit))
        return (0);
    zmin = JO_MIN(JO_MIN(JO_3D_VERTEX_Z(v[0]), JO_3D_VERTEX_Z(v[1])), JO_MIN(JO_3D_VERTEX_Z(v[2]), JO_3D_VERTEX_Z(v[3])));
    if (tiles->depth != 0 && zmin > tiles->depth)
        return (0);
    zmax = JO_MAX(JO_MAX(JO_3D_VERTEX_Z(v[0]), JO_3D_VERTEX_Z(v[1])), JO_MAX(JO_3D_VERTEX_Z(v[2]), JO_3D_VERTEX_Z(v[3])));
    if (zmax - zmin < JO_DIV_BY_8(zmin))
        return (0);
    error = jo_3d_slide_error(size, zmin, zmax);
    if (error <= limit)
        return (0);
    for (n = 2; n < JO_3D_BANDS_MAX && error > limit * n; n *= 2)
        ;
    n = jo_3d_band_aligned(texture, n);
    return (n != 0 ? n | turned : 0);
}

/** @brief Check if a polygon of a texture without tiles would be drawn better with them (see jo_3d_want_tiles()): through
 *  the near plane or far outside of the screen, or spread in depth (from half of the distortion of
 *  jo_3d_subdivision_level_unbudgeted(): the tiles are made before the polygon comes nearer)
 *  @param tiles Settings of the texture (its error, its depth), JO_NULL: a texture never set (the defaults)
 */
static __attribute__((noinline)) bool       jo_3d_tiles_wanted(jo_3d_vertex * const v[4], const unsigned int any,
                                                               const jo_3d_texture_tiles * const tiles)
{
    jo_fixed                                zmin;
    int                                     limit;

    if (any & (JO_3D_CODE_NEAR | JO_3D_CODE_VIEW | JO_3D_CODE_GUARD))
        return (true);
    zmin = JO_MIN(JO_MIN(JO_3D_VERTEX_Z(v[0]), JO_3D_VERTEX_Z(v[1])), JO_MIN(JO_3D_VERTEX_Z(v[2]), JO_3D_VERTEX_Z(v[3])));
    if (tiles != JO_NULL && tiles->depth != 0 && zmin > tiles->depth)
        return (false);
    limit = jo_3d_cut_limit(tiles);
    return (jo_3d_quad_level(v, JO_MAX(1, JO_DIV_BY_2(limit)), 2) != 0);
}

/** @brief Check if a textured polygon must be drawn in parts (see jo_3d_subdivision_level_unbudgeted())
 *  @return Parts per side (2 or 4), 0: drawn as one polygon, -n: in n bands (see jo_3d_band_count())
 *  @remarks The budget of the VDP1 commands: the frame is nearly full (a room with many polygons near the camera,
 *  characters), the polygons are not cut any more for the perspective (a texture slides a little), the others still fit
 *  (the commands after the last one were not drawn: polygons missing). Read only for a polygon to cut (3 reads of the
 *  counts of the 2 CPUs through their cache-through addresses for each polygon)
 */
static  __jo_force_inline int               jo_3d_subdivision_level(const jo_3d_cpu_context * const ctx, const unsigned int used,
                                                                    jo_3d_vertex * const v[4], const unsigned int any,
                                                                    const jo_3d_polygon_attribute * const a)
{
    const jo_3d_texture_tiles               *tiles;
    int                                     level;

    // (a piece of its texture chosen by the caller (a tile of an environment map): the tiles of the texture are not its
    // parts; cut with them, each polygon of a chrome object became 4 or 16 commands with the wrong pieces)
    if (!(a->sort & JO_3D_USE_TEXTURE) || ctx->texture_words != 0 || *(volatile bool *)JO_CACHE_THROUGH(&__jo_3d_whole_polygons))
    {
        JO_SUB_REASON(6);
        return (0);
    }
    tiles = __jo_3d_tiles[a->texture_id];
    // (a texture that repeats: a grid of cells, see jo_3d_emit_grid(); not a triangle)
    if (tiles != JO_NULL && tiles->cell != 0 && v[3] != v[2])
        return (-JO_3D_GRID_LEVEL);
    // (a texture never set: its tiles asked for as soon as a polygon needs them, spread in depth too)
    if (tiles == JO_NULL || tiles->levels == 0)
    {
        if (jo_3d_tiles_wanted(v, any, tiles))
            jo_3d_want_tiles(a->texture_id, JO_3D_TILE_WANTED);
        JO_SUB_REASON(7);
        return (0);
    }
    // (a texture without tiles: in bands of its lines, see jo_3d_band_count(); a negative level. Its tiles asked for when
    // they are needed: made at the end of the frame, see jo_3d_tile_cache_update())
    if (JO_3D_TILE_LEVEL_COUNT(tiles) == 0)
    {
        if (!(tiles->levels & JO_3D_TILES_NO_CACHE) && jo_3d_tiles_wanted(v, any, tiles))
            jo_3d_want_tiles(a->texture_id, JO_3D_TILE_WANTED);
        level = jo_3d_band_count(v, any, a, tiles);
        return (level != 0 && jo_3d_subdivision_spent(ctx, used, v) ? 0 : -level);
    }
    if (tiles->levels & JO_3D_TILES_CACHED)
    {
        *(volatile unsigned char *)JO_CACHE_THROUGH(&((jo_3d_texture_tiles *)tiles)->used) = __jo_3d_tile_frame;
        // (a part through the near plane gets the texture of its whole tile: the finer tiles keep it near its place)
        if ((any & JO_3D_CODE_NEAR) && JO_3D_TILE_LEVEL_COUNT(tiles) == JO_3D_TILE_LEVELS)
            jo_3d_want_tiles(a->texture_id, JO_3D_TILE_WANTED_FINE);
    }
    // (the parts that cross the near plane are drawn in smaller parts, see jo_3d_emit_tile(); the frame nearly full: 2 x 2
    // parts, they still get their part of the texture)
    if (any & (JO_3D_CODE_NEAR | JO_3D_CODE_VIEW))
        return (JO_3D_TILE_LEVEL_COUNT(tiles) >= 2 && jo_3d_frame_command_total(ctx, used) <= JO_3D_NEAR_SUBDIVISION_BUDGET ? 4 : 2);
    level = jo_3d_subdivision_level_unbudgeted(v, any, a, tiles);
    return (level != 0 && jo_3d_subdivision_spent(ctx, used, v) ? 0 : level);
}

/** @brief Common data of the parts of a subdivided polygon (see jo_3d_emit_subdivided_polygon()) */
typedef struct
{
    jo_3d_cpu_context                       *ctx;
    jo_fixed                                near_z;
    const jo_vdp1_window                    *w;
    int                                     right;
    int                                     bottom;
    const jo_3d_polygon                     *p;
    const jo_3d_polygon_attribute           *a;
    const jo_3d_texture_tiles               *tiles;
    bool                                    mirrored;
    bool                                    triangle;           // The polygon is a triangle (its last 2 vertices are the same)
    bool                                    flip_x;             // The tiles are read from the right (mirrored or flipped)
    bool                                    flip_y;             // The tiles are read from the bottom (flipped)
    bool                                    fast;               // Its parts by jo_3d_emit_part() (see jo_3d_emit_subdivided_polygon())
    unsigned int                            tile_words[JO_3D_TILE_FINE_LEVELS]; // Texture words of the command of the first tile of each
    unsigned int                            tile_step[JO_3D_TILE_FINE_LEVELS];  // level (address and size, see jo_3d_emit_tile_part()),
                                                                // and from a tile to the next
    jo_vdp1_command                         *commands;
    unsigned short                          *keys;
    unsigned int                            reserved;
    unsigned int                            *used;
    jo_3d_light_context                     *light;
    jo_3d_clip_context                      *context;
}                                           jo_3d_subdivision;

/** @brief Largest distance to the center of the screen of the corners of a cell drawn as it is (pixels, see jo_3d_emit_cell()):
 *  the VDP1 spends its time on the pixels out of the screen too (a tile of a big wall next to the camera with a corner 700
 *  pixels under the screen: the VDP1 was still drawing it at the end of the frame, the nearest parts drawn after it lost) */
# define JO_3D_CELL_LIMIT                   (__jo_screen.width)


/** @brief Bytes of a line of a texture: 2 per pixel (RGB), 1 per pixel (256 colors), 2 pixels per byte (16 colors); a
 *  sprite of the engine or of the cache of the tiles */
static  __jo_force_inline int               jo_3d_tile_line_bytes(const jo_texture_definition * const texture)
{
    const jo_texture_definition * const     cache = &__jo_3d_tile_cache_level[0][0];
    int                                     mode;

    if (texture >= cache && texture < cache + JO_3D_TILE_CACHE_ENTRIES * JO_3D_TILE_LEVELS)
        mode = __jo_3d_tile_cache[(texture - cache) / JO_3D_TILE_LEVELS].cmode;
    else
        mode = __jo_sprite_pic[texture - __jo_sprite_def].color_mode;
    return (jo_3d_texel_bytes(texture->width, mode));
}

/** @brief The sprite of the tiles of a level: its tiles one under the other; the finer levels (see
 *  jo_3d_set_texture_subdivision_fine()) in one sprite, the 8 x 8 tiles then the 16 x 16 tiles (half as high: the first one is
 *  the tile 128 of the sprite at their height)
 *  @param tiles The tiles of the texture
 *  @param level Level (0: 2 x 2 tiles, 1: 4 x 4, 2: 8 x 8, 3: 16 x 16)
 *  @param th Output: the lines of a tile
 *  @param first Output: the index of the first tile of the level in the sprite (tiles of th lines)
 *  @return The sprite
 */
static const jo_texture_definition          *jo_3d_tile_level(const jo_3d_texture_tiles * const tiles, const int level, int * const th,
                                                              int * const first)
{
    const jo_texture_definition             *texture;

    if (!(tiles->levels & JO_3D_TILES_CACHED))
        texture = &__jo_sprite_def[tiles->sprite[JO_MIN(level, JO_3D_TILE_LEVELS)]];
    else if (level < JO_3D_TILE_LEVELS)
        texture = &__jo_3d_tile_cache_level[tiles->cache][level];
    else
        texture = &__jo_3d_tile_cache_level[(int)__jo_3d_tile_cache[tiles->cache].fine][0];
    *first = 0;
    // (the sprite: n x n tiles of th lines; the finer one 64 tiles of th8 lines and 256 of th8 / 2: 192 x th8)
    if (level == 0)
        *th = texture->height >> 2;
    else if (level == 1)
        *th = texture->height >> 4;
    else if (level == 2)
        *th = texture->height / JO_3D_FINE_SPRITE_LINES_PER_8;
    else
    {
        *th = texture->height / JO_MULT_BY_2(JO_3D_FINE_SPRITE_LINES_PER_8);
        *first = 128;
    }
    return (texture);
}
/** @brief One edge of jo_3d_grow_borders(): from the corner k to the corner n (constants once inlined: no shift by a variable
 *  amount, the SH-2 has no barrel shifter) */
static  __jo_force_inline void              jo_3d_grow_edge(const int x[4], const int y[4], int dx[4], int dy[4], int nx[4], int ny[4],
                                                            const int cx, const int cy, const int k, const int n)
{
    int                                     ex;
    int                                     ey;

    // The normal of the edge toward the outside: the side of the middle of the edge, seen from the middle of the part
    // (4 x the distances: no division)
    ex = y[n] - y[k];
    ey = x[k] - x[n];
    if (ex * (JO_MULT_BY_2(x[k] + x[n]) - cx) + ey * (JO_MULT_BY_2(y[k] + y[n]) - cy) < 0)
    {
        ex = -ex;
        ey = -ey;
    }
    nx[k] = ex;
    ny[k] = ey;
    if (ex == 0 && ey == 0)
        return;
    if (JO_ABS(ex) >= JO_ABS(ey))
        dx[k] = dx[n] = ex > 0 ? 1 : -1;
    else
        dy[k] = dy[n] = ey > 0 ? 1 : -1;
}

/** @brief Longest move of a corner of a cell by jo_3d_grow_corner() (pixels, along X and Y) */
# ifndef JO_3D_GROW_CORNER_MAX
#  define JO_3D_GROW_CORNER_MAX             (8)
# endif

/** @brief A quotient rounded away from 0 (see jo_3d_grow_corner()) */
static int                                  jo_3d_grow_quotient(const int dividend, const int divisor)
{
    int                                     q;

    q = jo_int_div(JO_ABS(dividend) + JO_ABS(divisor) - 1, JO_ABS(divisor));
    return ((dividend < 0) != (divisor < 0) ? -q : q);
}

/** @brief One corner of a cell 1 pixel bigger on its 4 edges (see jo_3d_grow_borders()): the corner k between the edge p (that
 *  ends at it) and its own edge (to the corner n), moved by each of them 1 pixel along X or Y. At the sharp corner of a lean
 *  cell, these 2 moves took an edge back to where it was, or inside of the cell (the background was seen along it, between
 *  the cell and the polygon next to it): the corner goes where the 2 edges moved cross, JO_3D_GROW_CORNER_MAX pixels away at
 *  most
 *  @param nx Normals of the edges toward the outside (X)
 *  @param ny Normals of the edges toward the outside (Y)
 *  @param dx Move of the corner (X): the one of jo_3d_grow_borders(), changed here
 *  @param dy Move of the corner (Y)
 */
static  __jo_force_inline void              jo_3d_grow_corner(const int x[4], const int y[4], const int nx[4], const int ny[4], const int p,
                                                              const int k, const int n, int * const dx, int * const dy)
{
    int                                     e1x;
    int                                     e1y;
    int                                     e2x;
    int                                     e2y;
    int                                     px;
    int                                     py;
    int                                     kx;
    int                                     ky;
    int                                     cross;
    int                                     along;

    if ((nx[p] * *dx + ny[p] * *dy > 0 && nx[k] * *dx + ny[k] * *dy > 0) || (nx[p] | ny[p]) == 0 || (nx[k] | ny[k]) == 0)
        return;
    e1x = x[k] - x[p];
    e1y = y[k] - y[p];
    e2x = x[n] - x[k];
    e2y = y[n] - y[k];
    cross = e1x * e2y - e1y * e2x;
    if (cross == 0)
        return;
    // (the moves of the 2 edges: 1 pixel along the main direction of their normals)
    px = JO_ABS(nx[p]) >= JO_ABS(ny[p]) ? (nx[p] > 0 ? 1 : -1) : 0;
    py = px != 0 ? 0 : (ny[p] > 0 ? 1 : -1);
    kx = JO_ABS(nx[k]) >= JO_ABS(ny[k]) ? (nx[k] > 0 ? 1 : -1) : 0;
    ky = kx != 0 ? 0 : (ny[k] > 0 ? 1 : -1);
    along = (kx - px) * e2y - (ky - py) * e2x;
    px += jo_3d_grow_quotient(along * e1x, cross);
    py += jo_3d_grow_quotient(along * e1y, cross);
    // (a very sharp corner: not as far as the crossing, a long spike over the polygons next to the cell)
    while (JO_ABS(px) > JO_3D_GROW_CORNER_MAX || JO_ABS(py) > JO_3D_GROW_CORNER_MAX)
    {
        px /= 2;
        py /= 2;
    }
    *dx = px;
    *dy = py;
}

/** @brief The body of jo_3d_grow_borders() and of jo_3d_grow_cell()
 *  @param cell A cell (its 4 edges moved): its sharp corners by jo_3d_grow_corner()
 */
static __attribute__((noinline)) void       jo_3d_grow_quad(jo_3d_vertex * const in[4], jo_3d_vertex out[4], const unsigned int borders,
                                                            const bool cell)
{
    int                                     x[4];
    int                                     y[4];
    int                                     dx[4];
    int                                     dy[4];
    int                                     nx[4];
    int                                     ny[4];
    int                                     cx;
    int                                     cy;
    int                                     k;

    JO_ZERO(cx);
    JO_ZERO(cy);
    for (JO_ZERO(k); k < 4; ++k)
    {
        x[k] = JO_3D_VERTEX_X(in[k]);
        y[k] = JO_3D_VERTEX_Y(in[k]);
        cx += x[k];
        cy += y[k];
        JO_ZERO(dx[k]);
        JO_ZERO(dy[k]);
        JO_ZERO(nx[k]);
        JO_ZERO(ny[k]);
    }
    for (JO_ZERO(k); k < 4; ++k)
        if (borders & (1u << k))
            jo_3d_grow_edge(x, y, dx, dy, nx, ny, cx, cy, k, (k + 1) & 3);
    for (JO_ZERO(k); cell && k < 4; ++k)
        jo_3d_grow_corner(x, y, nx, ny, (k + 3) & 3, k, (k + 1) & 3, &dx[k], &dy[k]);
    for (JO_ZERO(k); k < 4; ++k)
    {
        out[k].xy = JO_3D_PACK_XY(x[k] + dx[k], y[k] + dy[k]);
        out[k].zc = in[k]->zc;
    }
}

/** @brief A part of a subdivided polygon 1 pixel bigger on the screen on the edges of the polygon only: each of these edges
 *  moves 1 pixel away from the middle of the part (along X or Y: the main direction of its normal). The edges between 2
 *  parts are not moved (the same vertices: the parts don't overlap); an edge of the polygon has new vertices that are not
 *  exactly on the edge of the polygon next to it (a line of background was seen between them)
 *  @param in Corners (A, B, C, D)
 *  @param out Corners moved (the depth and the outcode kept)
 *  @param borders Edges moved: bit k for the edge from the corner k to the corner k + 1
 */
static void                                 jo_3d_grow_borders(jo_3d_vertex * const in[4], jo_3d_vertex out[4], const unsigned int borders)
{
    jo_3d_grow_quad(in, out, borders, false);
}

/** @brief A cell 1 pixel bigger on its 4 edges (see jo_3d_grow_borders() and jo_3d_grow_corner())
 *  @param in Corners (A, B, C, D)
 *  @param out Corners moved (the depth and the outcode kept)
 */
static void                                 jo_3d_grow_cell(jo_3d_vertex * const in[4], jo_3d_vertex out[4])
{
    jo_3d_grow_quad(in, out, 15u, true);
}

/** @brief Pixels around the screen kept by jo_3d_misses_screen() (the parts are drawn 1 pixel bigger) */
# define JO_3D_MISS_MARGIN                  (2)

/** @brief Outcodes on a side of the screen and on its top or its bottom: a polygon over a corner of the screen, or beyond it */
# define JO_3D_CODES_OVER_CORNER(ANY)       (((ANY) & (JO_3D_CODE_LEFT | JO_3D_CODE_RIGHT)) && ((ANY) & (JO_3D_CODE_TOP | JO_3D_CODE_BOTTOM)))

/** @brief The side of a line where the whole screen is
 *  @param x, y A point of the line
 *  @param dx, dy Its direction
 *  @return 1 or -1: the side (see jo_3d_side_of_line()), 0: the line crosses the screen
 */
static __attribute__((noinline)) int        jo_3d_screen_side(const int x, const int y, const int dx, const int dy, const int right, const int bottom)
{
    const int                               left_x = -JO_3D_MISS_MARGIN - x;
    const int                               right_x = right + JO_3D_MISS_MARGIN - x;
    const int                               top_y = -JO_3D_MISS_MARGIN - y;
    const int                               bottom_y = bottom + JO_3D_MISS_MARGIN - y;

    // (the corner of the screen the farthest on each side)
    if (dx * (dx > 0 ? top_y : bottom_y) - dy * (dy > 0 ? right_x : left_x) > 0)
        return (1);
    return (dx * (dx > 0 ? bottom_y : top_y) - dy * (dy > 0 ? left_x : right_x) < 0 ? -1 : 0);
}

/** @brief The side of a line where a point is: positive, negative, 0 on the line
 *  @param x, y The point, from a point of the line
 *  @param dx, dy Direction of the line
 */
static  __jo_force_inline int               jo_3d_side_of_line(const int x, const int y, const int dx, const int dy)
{
    return (dx * y - dy * x);
}

/** @brief Check if a polygon beyond a corner of the screen does not touch it: not all its vertices are out of the same side, but
 *  one of its edges has the polygon on one side and the whole screen on the other. The VDP1 went through all its pixels (the
 *  border of a road that passes under a corner of the screen: 45000 pixels, a fifth of the time of a frame)
 *  @param v Its 4 vertices, projected inside of the guard band
 *  @param right, bottom Last pixels of the screen
 */
static bool __attribute__((noinline))       jo_3d_misses_screen(jo_3d_vertex * const v[4], const int right, const int bottom)
{
    int                                     x[4];
    int                                     y[4];
    int                                     dx;
    int                                     dy;
    int                                     side;
    int                                     i;
    int                                     k;

    for (JO_ZERO(k); k < 4; ++k)
    {
        x[k] = JO_3D_VERTEX_X(v[k]);
        y[k] = JO_3D_VERTEX_Y(v[k]);
    }
    for (JO_ZERO(k); k < 4; ++k)
    {
        i = (k + 1) & 3;
        dx = x[i] - x[k];
        dy = y[i] - y[k];
        side = jo_3d_screen_side(x[k], y[k], dx, dy, right, bottom);
        if (side == 0)
            continue;
        i = (k + 2) & 3;
        if (jo_3d_side_of_line(x[i] - x[k], y[i] - y[k], dx, dy) * side > 0)
            continue;
        i = (k + 3) & 3;
        if (jo_3d_side_of_line(x[i] - x[k], y[i] - y[k], dx, dy) * side <= 0)
            return (true);
    }
    return (false);
}

/** @brief Check if a part of a subdivided polygon is big on the screen (see JO_3D_CROP_EXTENT) */
static __attribute__((noinline)) bool       jo_3d_part_is_big(jo_3d_vertex * const corners[4])
{
    int                                     x[4];
    int                                     y[4];
    int                                     k;

    for (JO_ZERO(k); k < 4; ++k)
    {
        x[k] = JO_3D_VERTEX_X(corners[k]);
        y[k] = JO_3D_VERTEX_Y(corners[k]);
    }
    return (JO_MAX(JO_MAX(x[0], x[1]), JO_MAX(x[2], x[3])) - JO_MIN(JO_MIN(x[0], x[1]), JO_MIN(x[2], x[3])) >= JO_3D_CROP_EXTENT ||
            JO_MAX(JO_MAX(y[0], y[1]), JO_MAX(y[2], y[3])) - JO_MIN(JO_MIN(y[0], y[1]), JO_MIN(y[2], y[3])) >= JO_3D_CROP_EXTENT);
}

/** @brief The range of a part along the lines of its tile that may be on the screen (see jo_3d_crop_part()): outside of it,
 *  the lines of the part (from a point of the edge A-D to the point of the edge B-C at the same fraction) are beyond the
 *  same edge of the screen (with JO_3D_CROP_MARGIN), the whole line out of the screen. An edge of the screen cuts the
 *  edge A-D at f(t) = 0, f linear along it (f <= 0 inside), the edge B-C at g(t) = 0: the lines of the part are beyond
 *  the edge for the t where both f and g are positive, a range with an end at 0 (the start of the part) or at 1 (its end)
 *  @param s Subdivided polygon
 *  @param corners The 4 corners projected (A: top left, B: top right, C: bottom right, D: bottom left)
 *  @param range Output: the range [t0, t1] kept (Q16, 0: the first line of the tile, JO_FIXED_1: its end)
 *  @return false if the range is empty
 *  @remarks A part with both its edges A-D and B-C out of the screen can cover the screen (its lines cross it from one side
 *  to the other): only the lines with both ends beyond the same edge are left out
 */
static bool                                 jo_3d_part_visible_range(const jo_3d_subdivision * const s, jo_3d_vertex * const corners[4],
                                                                     jo_fixed range[2])
{
    int                                     x[4];
    int                                     y[4];
    int                                     f[4];
    jo_fixed                                lo;
    jo_fixed                                hi;
    jo_fixed                                t;
    int                                     j;
    int                                     k;

    for (JO_ZERO(k); k < 4; ++k)
    {
        x[k] = JO_3D_VERTEX_X(corners[k]);
        y[k] = JO_3D_VERTEX_Y(corners[k]);
    }
    range[0] = 0;
    range[1] = JO_FIXED_1;
    for (JO_ZERO(j); j < 4; ++j)
    {
        // (f[0], f[1]: the edge A-D at its start and its end, f[2], f[3]: the edge B-C)
        switch (j)
        {
            case 0:
                f[0] = -x[0] - JO_3D_CROP_MARGIN;
                f[1] = -x[3] - JO_3D_CROP_MARGIN;
                f[2] = -x[1] - JO_3D_CROP_MARGIN;
                f[3] = -x[2] - JO_3D_CROP_MARGIN;
                break;
            case 1:
                f[0] = x[0] - s->right - JO_3D_CROP_MARGIN;
                f[1] = x[3] - s->right - JO_3D_CROP_MARGIN;
                f[2] = x[1] - s->right - JO_3D_CROP_MARGIN;
                f[3] = x[2] - s->right - JO_3D_CROP_MARGIN;
                break;
            case 2:
                f[0] = -y[0] - JO_3D_CROP_MARGIN;
                f[1] = -y[3] - JO_3D_CROP_MARGIN;
                f[2] = -y[1] - JO_3D_CROP_MARGIN;
                f[3] = -y[2] - JO_3D_CROP_MARGIN;
                break;
            default:
                f[0] = y[0] - s->bottom - JO_3D_CROP_MARGIN;
                f[1] = y[3] - s->bottom - JO_3D_CROP_MARGIN;
                f[2] = y[1] - s->bottom - JO_3D_CROP_MARGIN;
                f[3] = y[2] - s->bottom - JO_3D_CROP_MARGIN;
                break;
        }
        // The t where both edges are beyond the edge of the screen: [lo, hi]
        lo = 0;
        hi = JO_FIXED_1;
        for (JO_ZERO(k); k < 4 && lo <= hi; k += 2)
        {
            if (f[k] <= 0 && f[k + 1] <= 0)
                hi = -1;    // (never beyond)
            else if (f[k] > 0 && f[k + 1] <= 0)
            {
                // (beyond at the start: [0, t[)
                t = jo_fixed_div(jo_int2fixed(f[k]), jo_int2fixed(f[k] - f[k + 1]));
                hi = JO_MIN(hi, t);
            }
            else if (f[k] <= 0 && f[k + 1] > 0)
            {
                // (beyond at the end: ]t, 1])
                t = jo_fixed_div(jo_int2fixed(-f[k]), jo_int2fixed(f[k + 1] - f[k]));
                lo = JO_MAX(lo, t);
            }
        }
        if (lo > hi)
            continue;
        if (lo == 0 && hi == JO_FIXED_1)
            return (false);
        if (lo == 0)
            range[0] = JO_MAX(range[0], hi);
        if (hi == JO_FIXED_1)
            range[1] = JO_MIN(range[1], lo);
    }
    return (range[0] < range[1]);
}

/** @brief Cuts tried by jo_3d_corner_range() (a 16th of the part) */
# define JO_3D_CORNER_RANGE_STEPS           (4)

/** @brief Narrow the visible range of a part over a corner of the screen: its lines beyond the corner have an end out of a side
 *  and the other one out of the top or of the bottom, jo_3d_part_visible_range() keeps them. A line of the part with the screen on
 *  one side and an end of the part on the other: nothing to see from this line to this end
 *  @param range Input and output: see jo_3d_part_visible_range()
 */
static void                                 jo_3d_corner_range(const jo_3d_subdivision * const s, jo_3d_vertex * const corners[4],
                                                               jo_fixed range[2])
{
    int                                     x[4];
    int                                     y[4];
    jo_fixed                                hidden;
    jo_fixed                                seen;
    jo_fixed                                t;
    int                                     side;
    int                                     x0;
    int                                     y0;
    int                                     dx;
    int                                     dy;
    int                                     a;
    int                                     b;
    int                                     i;
    int                                     k;

    for (JO_ZERO(k); k < 4; ++k)
    {
        x[k] = JO_3D_VERTEX_X(corners[k]);
        y[k] = JO_3D_VERTEX_Y(corners[k]);
    }
    // (the end of the part, else its start)
    for (k = 1; k >= 0; --k)
    {
        a = k == 1 ? 3 : 0;
        b = k == 1 ? 2 : 1;
        if (jo_3d_screen_side(x[a], y[a], x[b] - x[a], y[b] - y[a], s->right, s->bottom) == 0)
            continue;
        hidden = range[k];
        seen = range[1 - k];
        for (JO_ZERO(i); i < JO_3D_CORNER_RANGE_STEPS; ++i)
        {
            t = JO_DIV_BY_2(hidden + seen);
            x0 = x[0] + jo_fixed2int((x[3] - x[0]) * t);
            y0 = y[0] + jo_fixed2int((y[3] - y[0]) * t);
            dx = x[1] + jo_fixed2int((x[2] - x[1]) * t) - x0;
            dy = y[1] + jo_fixed2int((y[2] - y[1]) * t) - y0;
            side = jo_3d_screen_side(x0, y0, dx, dy, s->right, s->bottom);
            if (side != 0 && jo_3d_side_of_line(x[a] - x0, y[a] - y0, dx, dy) * side <= 0 &&
                jo_3d_side_of_line(x[b] - x0, y[b] - y0, dx, dy) * side <= 0)
                hidden = t;
            else
                seen = t;
        }
        if (hidden != range[k])
        {
            range[k] = hidden;
            return;
        }
    }
}

/** @brief The lines of a tile kept for a part cut where it leaves the screen (see jo_3d_crop_part())
 *  @param s Subdivided polygon (the tiles read from the bottom: the other end of the tile)
 *  @param th Lines of the tile
 *  @param range The visible range of the part along the lines of the tile (input), the range of the lines kept (output: the
 *  cut on a line of the tile, the texture is not distorted)
 *  @param lines Output: the first line kept and the one after the last
 *  @return false if the whole tile is kept (no cut)
 */
static bool                                 jo_3d_crop_rows(const jo_3d_subdivision * const s, const int th, jo_fixed range[2], int lines[2])
{
    int                                     first;
    int                                     last;

    first = (int)(((long long)range[0] * th) >> 16);
    last = (int)((((long long)range[1] * th) + 0xFFFF) >> 16);
    first = JO_MAX(0, JO_MIN(first, th - 1));
    last = JO_MAX(first + 1, JO_MIN(last, th));
    // (less than a fourth of the lines removed: not worth the CPU time of the cut)
    if (JO_MULT_BY_4(last - first) > 3 * th)
        return (false);
    range[0] = jo_fixed_div(jo_int2fixed(first), jo_int2fixed(th));
    range[1] = jo_fixed_div(jo_int2fixed(last), jo_int2fixed(th));
    if (s->flip_y)
    {
        lines[0] = th - last;
        lines[1] = th - first;
    }
    else
    {
        lines[0] = first;
        lines[1] = last;
    }
    return (true);
}

/** @brief Draw a part of a subdivided polygon cut along the lines of its tile: the texture words of its lines
 *  @param texture Tiles of the level of the part (one under the other in a sprite)
 *  @param row First line of the tile (or of its lines seen) in the sprite
 *  @param lines The first line kept and the one after the last (see jo_3d_crop_rows())
 */
static  __jo_force_inline unsigned int      jo_3d_cropped_texture_words(const jo_texture_definition * const texture, const int row,
                                                                        const int lines[2])
{
    int                                     line_bytes;
    int                                     first;

    line_bytes = jo_3d_tile_line_bytes(texture);
    first = lines[0];
    // (a line starts at a multiple of 8 bytes, the unit of the addresses of the VDP1)
    if (JO_MOD_POW2((row + first) * line_bytes, 8) != 0)
        --first;
    return (((unsigned int)(texture->adr + JO_DIV_BY_8((row + first) * line_bytes)) << 16) |
            ((unsigned int)JO_DIV_BY_8(texture->width) << 8) | (unsigned int)(lines[1] - first));
}

/** @brief Gouraud colors of the corners of a part cut along the lines of its tile (see jo_3d_crop_part())
 *  @param colors Gouraud colors of the 4 corners of the part
 *  @param range The range kept
 *  @param out Output: the colors of the 4 corners of the piece
 */
static void                                 jo_3d_cropped_colors(const unsigned short * const colors, const jo_fixed range[2], unsigned short out[4])
{
    out[0] = jo_3d_gouraud_color(colors, 0, range[0]);
    out[1] = jo_3d_gouraud_color(colors, JO_FIXED_1, range[0]);
    out[2] = jo_3d_gouraud_color(colors, JO_FIXED_1, range[1]);
    out[3] = jo_3d_gouraud_color(colors, 0, range[1]);
}

/** @brief Draw a part of a subdivided polygon partly out of the screen cut along the lines of its tile where it leaves
 *  the screen (see JO_3D_CROP_EXTENT): the piece out of the screen is not drawn. The VDP1 draws the lines of a part from
 *  its edge A-D to its edge B-C with the lines of the tile spread evenly on the screen (no perspective): the piece gets
 *  its lines of the tile, cut on the screen at the same fractions, the pixels drawn are the same (the VDP1 can start a
 *  texture at any line)
 *  @param s Subdivided polygon
 *  @param corners The 4 corners projected (A: top left, B: top right, C: bottom right, D: bottom left)
 *  @param colors Gouraud colors of the 4 corners, JO_NULL: none
 *  @param texture Tiles of the level of the part (one under the other in a sprite)
 *  @param row First line of the tile (or of its lines seen) in the sprite
 *  @param th Its lines
 *  @param borders Edges of the part on the edges of the polygon (see jo_3d_grow_borders()), 0: none
 *  @param result Output: false if the command table is full
 *  @return false if the part is not cut (drawn by the caller)
 */
static bool                                 jo_3d_crop_part(const jo_3d_subdivision * const s, jo_3d_vertex * const corners[4],
                                                            const unsigned short * const colors, const jo_texture_definition * const texture,
                                                            const int row, const int th, const unsigned int borders, bool * const result)
{
    jo_fixed                                range[2];
    jo_3d_vertex                            piece[4];
    jo_3d_vertex                            grown[4];
    jo_3d_vertex                            *v[4];
    unsigned short                          piece_colors[4];
    unsigned int                            codes[4];
    int                                     lines[2];
    int                                     k;
    int                                     n;

    for (JO_ZERO(k); k < 4; ++k)
        codes[k] = jo_3d_screen_code(JO_3D_VERTEX_X(corners[k]), JO_3D_VERTEX_Y(corners[k]), s->right, s->bottom, 0) & JO_3D_CODE_SCREEN;
    // (a cut along the lines of the tile removes something only when both corners of an end of the tile (its first line: A and B,
    // or its last line: C and D) are out of the screen)
    if (!(codes[0] && codes[1]) && !(codes[2] && codes[3]))
        return (false);
    // The range along the lines of the tile that may be on the screen
    range[0] = 0;
    range[1] = JO_FIXED_1;
    if (((codes[0] & codes[1]) || (codes[2] & codes[3])) && !jo_3d_part_visible_range(s, corners, range))
    {
        // (out of the screen: nothing to draw. The words of the tile set by the caller forgotten, as after a piece drawn:
        // the tile of a part that crosses the near plane stayed, the next textured polygons of
        // the CPU were drawn with it, the next objects by the slow C loop)
        s->ctx->texture_words = 0;
        *result = true;
        return (true);
    }
    if (JO_3D_CODES_OVER_CORNER(codes[0] | codes[1] | codes[2] | codes[3]))
        jo_3d_corner_range(s, corners, range);
    if (!jo_3d_crop_rows(s, th, range, lines))
        return (false);
    // The piece: along A-D and B-C on the screen (the depths too: the sort key)
    for (JO_ZERO(k); k < 4; ++k)
    {
        n = k < 2 ? k : 1 - (k & 1);    // (0, 1, 1, 0: the start of the edge)
        jo_3d_set_vertex(&piece[k],
                         JO_3D_VERTEX_X(corners[n]) + jo_fixed2int(jo_fixed_mult(jo_int2fixed(JO_3D_VERTEX_X(corners[3 - n]) - JO_3D_VERTEX_X(corners[n])), range[k < 2 ? 0 : 1])),
                         JO_3D_VERTEX_Y(corners[n]) + jo_fixed2int(jo_fixed_mult(jo_int2fixed(JO_3D_VERTEX_Y(corners[3 - n]) - JO_3D_VERTEX_Y(corners[n])), range[k < 2 ? 0 : 1])),
                         corners[n]->zc + jo_fixed_mult(corners[3 - n]->zc - corners[n]->zc, range[k < 2 ? 0 : 1]), 0);
        v[k] = &piece[k];
    }
    s->ctx->texture_words = jo_3d_cropped_texture_words(texture, row, lines);
    if (colors != JO_NULL)
        jo_3d_cropped_colors(colors, range, piece_colors);
    // (the edges of the polygon that are kept: the cuts are out of the screen)
    if (borders != 0)
    {
        jo_3d_grow_borders(v, grown, borders & ((range[0] > 0 ? 0u : 1u) | 2u | (range[1] < JO_FIXED_1 ? 0u : 4u) | 8u));
        for (JO_ZERO(k); k < 4; ++k)
            v[k] = &grown[k];
    }
    *result = jo_3d_emit_polygon_call(s->ctx, v[0], v[1], v[2], v[3], colors != JO_NULL ? piece_colors : JO_NULL, s->p, s->a,
                                      s->commands, s->keys, s->reserved, s->used, s->light);
    s->ctx->texture_words = 0;
    return (true);
}


/** @brief A cell of a part of a subdivided polygon (see jo_3d_emit_cells()): its columns and its lines in the tile, as they
 *  are drawn from the corner A of the part (before the flips) */
typedef struct
{
    short                                   c0;
    short                                   c1;
    short                                   r0;
    short                                   r1;
}                                           jo_3d_cell;

/** @brief A place in the VRAM for a piece of a tile narrower than the tile, in the set of the frame (see JO_3D_CELL_SET_BYTES)
 *  @param ctx CPU
 *  @param bytes Bytes (a multiple of 8, the unit of the addresses of the VDP1)
 *  @return Its offset in the VRAM (bytes), 0: none (no sets yet: asked for, or the set of the frame is full)
 */
static unsigned int                         jo_3d_cell_block(jo_3d_cpu_context * const ctx, const unsigned int bytes)
{
    volatile unsigned int                   *used;
    unsigned int                            scratch;
    int                                     cpu;

    // (taken by the master CPU at the end of a frame: read through the cache-through address by the slave CPU)
    scratch = *(volatile unsigned int *)JO_CACHE_THROUGH(&__jo_3d_cell_scratch);
    if (scratch == 0)
    {
        *(volatile bool *)JO_CACHE_THROUGH(&__jo_3d_cell_scratch_wanted) = true;
        return (0);
    }
    // (the bytes of the other CPU read through the cache: it may take more meanwhile, the CPUs don't meet before the end)
    used = (volatile unsigned int *)JO_CACHE_THROUGH(__jo_3d_cell_blocks_used);
    cpu = ctx->slave ? 1 : 0;
    if (ctx->cell_block_count + bytes + used[1 - cpu] > JO_3D_CELL_SET_BYTES)
        return (0);
    ctx->cell_block_count += bytes;
    used[cpu] = ctx->cell_block_count;
    return (scratch + (cpu ? ctx->cell_block_first - ctx->cell_block_count : ctx->cell_block_first + ctx->cell_block_count - bytes));
}

/** @brief Copy columns of lines of a tile into a block: each texel repeated so that a line has 8 texels at least (the width
 *  of a texture of the VDP1 is a multiple of 8: the VDP1 spreads the line over the cell, the same place on the screen)
 *  @param dst Block (VRAM)
 *  @param src First line in the sprite of the tiles (VRAM)
 *  @param line_bytes Bytes of a line of the sprite
 *  @param bits Bits of a texel (4, 8 or 16)
 *  @param u0 First column
 *  @param w Columns (a multiple of 8, or 1, 2 or 4)
 *  @param h Lines
 */
static void                                 jo_3d_cell_copy(volatile unsigned short *dst, const volatile unsigned char *src,
                                                            const int line_bytes, const int bits, const int u0, const int w, const int h)
{
    const volatile unsigned short           *line;
    unsigned int                            word;
    unsigned int                            texel;
    unsigned int                            read;
    int                                     filled;
    int                                     repeat;
    int                                     index;
    int                                     last;
    int                                     col;
    int                                     x;
    int                                     y;
    int                                     r;

    repeat = w >= 8 ? 1 : (w == 4 ? 2 : (w == 2 ? 4 : 8));
    // (whole words: each read of the VRAM waits for the VDP1)
    if (repeat == 1 && JO_MOD_POW2(u0 * bits, 16) == 0)
    {
        col = JO_DIV_BY_16(u0 * bits);
        r = JO_DIV_BY_16(w * bits);
        for (JO_ZERO(y); y < h; ++y, src += line_bytes)
        {
            line = (const volatile unsigned short *)src + col;
            for (JO_ZERO(x); x < r; ++x)
                *dst++ = line[x];
        }
        return;
    }
    // (each word of the line read once for its texels)
    JO_ZERO(read);
    for (JO_ZERO(y); y < h; ++y, src += line_bytes)
    {
        line = (const volatile unsigned short *)src;
        JO_ZERO(word);
        JO_ZERO(filled);
        last = -1;
        for (JO_ZERO(x); x < w; ++x)
        {
            col = u0 + x;
            index = bits == 16 ? col : (bits == 8 ? JO_DIV_BY_2(col) : JO_DIV_BY_4(col));
            if (index != last)
            {
                read = line[index];
                last = index;
            }
            if (bits == 16)
            {
                texel = read;
                for (JO_ZERO(r); r < repeat; ++r)
                    *dst++ = (unsigned short)texel;
                continue;
            }
            if (bits == 8)
            {
                texel = (col & 1) ? (read & 0xFF) : (read >> 8);
                for (JO_ZERO(r); r < repeat; ++r)
                {
                    word = (word << 8) | texel;
                    if (++filled == 2)
                    {
                        *dst++ = (unsigned short)word;
                        JO_ZERO(word);
                        JO_ZERO(filled);
                    }
                }
                continue;
            }
            texel = read;
            switch (col & 3)
            {
                case 0:
                    texel >>= 12;
                    break;
                case 1:
                    texel >>= 8;
                    break;
                case 2:
                    texel >>= 4;
                    break;
                default:
                    break;
            }
            texel &= 0xF;
            for (JO_ZERO(r); r < repeat; ++r)
            {
                word = (word << 4) | texel;
                if (++filled == 4)
                {
                    *dst++ = (unsigned short)word;
                    JO_ZERO(word);
                    JO_ZERO(filled);
                }
            }
        }
    }
}

/** @brief The texture words of a cell (see jo_3d_cpu_context.texture_words): its lines of the tile (the VDP1 starts a texture
 *  at any line whose address is a multiple of 8 bytes), its columns copied into a block when it is narrower than the tile
 *  @param s Subdivided polygon
 *  @param texture Sprite of the tiles of the level
 *  @param row First line of the tile in the sprite
 *  @param th Lines of the tile
 *  @param bits Bits of a texel
 *  @param c Cell
 *  @param approximate The cell can't be cut: a piece bigger than a block gets the approximate words
 *  @param words Output: the texture words
 *  @return 1: done, 0: the piece is bigger than a block (the cell must be cut), -1: no block left or the piece too big
 *  (approximate words: its lines, all the columns of the tile)
 */
static int                                  jo_3d_cell_texture_words(const jo_3d_subdivision * const s, const jo_texture_definition * const texture,
                                                                     const int row, const int th, const int bits, const jo_3d_cell * const c,
                                                                     const bool approximate, unsigned int * const words)
{
    unsigned int                            block;
    int                                     line_bytes;
    int                                     u0;
    int                                     u1;
    int                                     v0;
    int                                     v1;
    int                                     width;
    int                                     bytes;

    line_bytes = jo_3d_tile_line_bytes(texture);
    u0 = s->flip_x ? texture->width - c->c1 : c->c0;
    u1 = s->flip_x ? texture->width - c->c0 : c->c1;
    v0 = s->flip_y ? th - c->r1 : c->r0;
    v1 = s->flip_y ? th - c->r0 : c->r1;
    if ((u0 == 0 && u1 == texture->width && JO_MOD_POW2((row + v0) * line_bytes, 8) == 0))
    {
        *words = ((unsigned int)(texture->adr + JO_DIV_BY_8((row + v0) * line_bytes)) << 16) |
                 ((unsigned int)JO_DIV_BY_8(texture->width) << 8) | (unsigned int)(v1 - v0);
        return (1);
    }
    width = JO_MAX(u1 - u0, 8);
    bytes = JO_MULT_BY_8(JO_DIV_BY_8(JO_DIV_BY_8(width * (v1 - v0) * bits) + 7));
    if (bytes > JO_3D_CELL_PIECE_BYTES && !approximate)
        return (0);
    if (bytes > JO_3D_CELL_PIECE_BYTES || (block = jo_3d_cell_block(s->ctx, (unsigned int)bytes)) == 0)
    {
        while (JO_MOD_POW2((row + v0) * line_bytes, 8) != 0)
            --v0;
        *words = ((unsigned int)(texture->adr + JO_DIV_BY_8((row + v0) * line_bytes)) << 16) |
                 ((unsigned int)JO_DIV_BY_8(texture->width) << 8) | (unsigned int)(v1 - v0);
        return (-1);
    }
    jo_3d_cell_copy((volatile unsigned short *)(JO_VDP1_VRAM + block),
                    (const volatile unsigned char *)(JO_VDP1_VRAM + JO_MULT_BY_8(texture->adr) + (row + v0) * line_bytes), line_bytes, bits,
                    u0, u1 - u0, v1 - v0);
    *words = ((unsigned int)JO_DIV_BY_8(block) << 16) | ((unsigned int)JO_DIV_BY_8(width) << 8) | (unsigned int)(v1 - v0);
    return (1);
}

/** @brief Draw a cell that can't be cut any more with the clipping (see jo_3d_emit_clipped_polygon()): a texel of the tile
 *  (one color, the same on its pieces), or the last cells of a part (their texture approximate)
 *  @return false if the command table is full
 */
static bool                                 jo_3d_emit_cell_clipped(const jo_3d_subdivision * const s, jo_3d_vertex * const v[4],
                                                                    const jo_fixed corner[4][3], const unsigned int any,
                                                                    const unsigned short * const colors, const unsigned int words)
{
    bool                                    result;

    s->ctx->texture_words = words;
    result = jo_3d_emit_clipped_polygon(s->ctx, v, corner, any, s->near_z, s->w, s->right, s->bottom, s->p, s->a, colors,
                                        s->commands, s->keys, s->reserved, s->used, s->light, s->context);
    s->ctx->texture_words = 0;
    return (result);
}

/** @brief The common data of the cells of a part (see jo_3d_emit_cells()) */
typedef struct
{
    const jo_3d_subdivision                 *s;
    const jo_texture_definition             *texture;   // Sprite of the tiles of the level
    int                                     row;        // First line of the tile in the sprite
    int                                     th;         // Lines of the tile
    int                                     bits;       // Bits of a texel
    bool                                    grow;       // The edges of the part 1 pixel bigger (see jo_3d_grow_borders())
    int                                     error;      // Distortion of the texture allowed (pixels, see jo_3d_cell_slides())
    int                                     drawn;      // Cells drawn
}                                           jo_3d_cells;

/** @brief Check if the texture slides more than allowed along an edge of a cell (see jo_3d_cell_slides())
 *  @param cc The part
 *  @param a First corner of the edge (projected)
 *  @param b Second corner
 */
static bool                                 jo_3d_cell_edge_slides(const jo_3d_cells * const cc, const jo_3d_vertex * const a,
                                                                   const jo_3d_vertex * const b)
{
    int                                     size;

    size = JO_MAX(JO_ABS(JO_3D_VERTEX_X(a) - JO_3D_VERTEX_X(b)), JO_ABS(JO_3D_VERTEX_Y(a) - JO_3D_VERTEX_Y(b)));
    if (size < JO_MULT_BY_2(cc->error))
        return (false);
    return (jo_3d_edge_level(a, b, size, cc->error, 2) != 1);
}

/** @brief Check if the texture of a cell on the screen slides with the perspective more than allowed (the VDP1 maps it without
 *  perspective: about its size x (zmax - zmin) / (zmax + zmin) / 4 pixels, see jo_3d_subdivision_level_unbudgeted())
 *  @param cc The part
 *  @param corners The 4 corners projected
 *  @param cut_u Output: the depths change along its columns (A-B, D-C)
 *  @param cut_v Output: the depths change along its lines (A-D, B-C)
 *  @return true if it must be cut
 */
static bool                                 jo_3d_cell_slides(const jo_3d_cells * const cc, jo_3d_vertex * const corners[4], bool * const cut_u,
                                                              bool * const cut_v)
{
    *cut_u = jo_3d_cell_edge_slides(cc, corners[0], corners[1]) || jo_3d_cell_edge_slides(cc, corners[3], corners[2]);
    *cut_v = jo_3d_cell_edge_slides(cc, corners[0], corners[3]) || jo_3d_cell_edge_slides(cc, corners[1], corners[2]);
    return (*cut_u || *cut_v);
}


/** @brief The view space positions lose these bits in the products of jo_3d_across_reach() (by a distance in pixels: 32 bits) */
# define JO_3D_ACROSS_SHIFT                 (10)
/** @brief Pixels kept between the points of jo_3d_emit_cell_across() and the guard band */
# define JO_3D_ACROSS_MARGIN                (4)

/** @brief One side of jo_3d_across_reach(): the plane through the eye whose points are at `pixels` from the center of the
 *  screen along an axis (side: 1 or -1)
 *  @return How far inside the point is (negative: outside)
 */
static  __jo_force_inline int               jo_3d_across_side(const jo_fixed along, const jo_fixed z, const int pd, const int pixels, const int side)
{
    return (pixels * (z >> JO_3D_ACROSS_SHIFT) - side * pd * (along >> JO_3D_ACROSS_SHIFT));
}

/** @brief How far a point can go from a corner of a cell toward another one that is behind the near plane or far outside
 *  of the screen, before it leaves the place where a point can be drawn (see jo_3d_emit_cell_across())
 *  @param from View space position of the corner
 *  @param to View space position of the other corner
 *  @param near_z The near plane of these points
 *  @param pd Projection distance (pixels)
 *  @param width Most pixels from the center of the screen along X
 *  @param height Most pixels from the center of the screen along Y
 *  @param plane Output: the plane it leaves by (0: the near plane, 1 and 2: the sides along X, 3 and 4: along Y)
 *  @return The part of the way (JO_FIXED_1: the whole way), -1: the corner itself is out
 */
static jo_fixed                             jo_3d_across_reach(const jo_fixed from[3], const jo_fixed to[3], const jo_fixed near_z, const int pd,
                                                               const int width, const int height, int * const plane)
{
    jo_fixed                                t;
    jo_fixed                                side_t;
    int                                     inside;
    int                                     outside;
    int                                     axis;
    int                                     side;

    if (from[2] <= near_z)
        return (-1);
    JO_ZERO(*plane);
    t = to[2] < near_z ? jo_fixed_div(from[2] - near_z, from[2] - to[2]) : JO_FIXED_1;
    for (JO_ZERO(axis); axis < 2; ++axis)
        for (JO_ZERO(side); side < 2; ++side)
        {
            inside = jo_3d_across_side(from[axis], from[2], pd, axis == 0 ? width : height, side == 0 ? -1 : 1);
            outside = jo_3d_across_side(to[axis], to[2], pd, axis == 0 ? width : height, side == 0 ? -1 : 1);
            if (inside < 0)
                return (-1);
            if (outside < 0 && (side_t = jo_fixed_div(inside, inside - outside)) < t)
            {
                t = side_t;
                *plane = 1 + JO_MULT_BY_2(axis) + side;
            }
        }
    return (t);
}

/** @brief A point of a line of the cuts of a polygon (an edge of the polygon or of a part, a row of its points), at t of the texture
 *  between its 2 ends: where the VDP1 puts it on a part drawn whole while the perspective moves it by less than the limit,
 *  at its place in the perspective from 2 times the limit, between the two in between. It depends on the 2 ends of the line
 *  only: 2 polygons or 2 parts next to each other put it at the same place, cut or not (the line of a road had a notch where
 *  a part cut met a part drawn whole), and it moves without a jump when the camera moves
 *  @param out The point (view space)
 *  @param a View space position of the first end
 *  @param b View space position of the second end
 *  @param va First end projected
 *  @param vb Second end projected
 *  @param t Place in the texture (Q16)
 */
static __attribute__((noinline)) void       jo_3d_cut_point(const jo_3d_texture_tiles * const tiles, jo_fixed out[3], const jo_fixed a[3],
                                                            const jo_fixed b[3], const jo_3d_vertex * const va, const jo_3d_vertex * const vb,
                                                            const jo_fixed t)
{
    const int                               half_pixels = jo_3d_cut_limit(tiles);
    long long                               error;
    long long                               limit;
    jo_fixed                                za;
    jo_fixed                                zb;
    jo_fixed                                flat;
    jo_fixed                                place;
    int                                     size;
    int                                     k;

    place = t;
    if (((va->zc | vb->zc) & (JO_3D_CODE_NEAR | JO_3D_CODE_VIEW)) == 0)
    {
        za = JO_DIV_BY_2(JO_3D_VERTEX_Z(va));
        zb = JO_DIV_BY_2(JO_3D_VERTEX_Z(vb));
        size = JO_MAX(JO_ABS(JO_3D_VERTEX_X(va) - JO_3D_VERTEX_X(vb)), JO_ABS(JO_3D_VERTEX_Y(va) - JO_3D_VERTEX_Y(vb)));
        error = (long long)size * JO_ABS(za - zb);
        limit = (long long)half_pixels * (za + zb);
        if (error < JO_MULT_BY_2(limit) && za != zb)
        {
            flat = jo_fixed_div(jo_fixed_mult(t, za), jo_fixed_mult(t, za) + jo_fixed_mult(JO_FIXED_1 - t, zb));
            if (error > limit && size >= JO_MULT_BY_2(half_pixels))
            {
                while (limit > JO_3D_CUT_WORD)
                {
                    error = JO_DIV_BY_16(error);
                    limit = JO_DIV_BY_16(limit);
                }
                flat += jo_fixed_mult(t - flat, jo_fixed_div((jo_fixed)(error - limit), (jo_fixed)limit));
            }
            place = flat;
        }
    }
    for (JO_ZERO(k); k < 3; ++k)
        out[k] = a[k] + jo_fixed_mult(b[k] - a[k], place);
}

/** @brief The view of the cuts of a polygon (see jo_3d_cut_middle()) */
typedef struct
{
    const jo_vdp1_window                    *w;
    jo_fixed                                near_z;
    jo_fixed                                pd;
    int                                     right;
    int                                     bottom;
    int                                     guard;
    int                                     half_pixels; // Distortion of the texture allowed (see jo_3d_cut_limit())
}                                           jo_3d_cut_view;

static void                                 jo_3d_set_cut_view(jo_3d_cut_view * const c, const jo_3d_cpu_context * const ctx,
                                                               const jo_3d_texture_tiles * const tiles, const jo_vdp1_window * const w,
                                                               const jo_fixed near_z, const int right, const int bottom)
{
    c->w = w;
    c->near_z = near_z;
    c->pd = *ctx->projection_distance;
    c->right = right;
    c->bottom = bottom;
    c->guard = jo_3d_texture_guard_band(ctx);
    c->half_pixels = jo_3d_cut_limit(tiles);
}

/** @brief The middle of a line of the cuts, projected (see jo_3d_cut_point(), t = 1 / 2)
 *  @param out The point (view space)
 *  @param v The point projected
 *  @remarks Where the VDP1 puts it without perspective, it is the middle of the 2 ends on the screen: no projection, and no
 *  hole along a polygon drawn whole
 */
static __attribute__((noinline)) void       jo_3d_cut_middle(const jo_3d_cut_view * const c, jo_fixed out[3], jo_3d_vertex * const v,
                                                             const jo_fixed a[3], const jo_fixed b[3], const jo_3d_vertex * const va,
                                                             const jo_3d_vertex * const vb)
{
    long long                               error;
    long long                               limit;
    jo_fixed                                za;
    jo_fixed                                zb;
    jo_fixed                                place;
    int                                     size;
    int                                     x;
    int                                     y;

    if (((va->zc | vb->zc) & (JO_3D_CODE_NEAR | JO_3D_CODE_VIEW)) == 0)
    {
        za = JO_DIV_BY_2(JO_3D_VERTEX_Z(va));
        zb = JO_DIV_BY_2(JO_3D_VERTEX_Z(vb));
        size = JO_MAX(JO_ABS(JO_3D_VERTEX_X(va) - JO_3D_VERTEX_X(vb)), JO_ABS(JO_3D_VERTEX_Y(va) - JO_3D_VERTEX_Y(vb)));
        error = (long long)size * JO_ABS(za - zb);
        limit = (long long)c->half_pixels * (za + zb);
        if (error < JO_MULT_BY_2(limit))
        {
            place = jo_fixed_div(za, za + zb);
            if (error <= limit || size < JO_MULT_BY_2(c->half_pixels))
            {
                out[0] = a[0] + jo_fixed_mult(b[0] - a[0], place);
                out[1] = a[1] + jo_fixed_mult(b[1] - a[1], place);
                out[2] = a[2] + jo_fixed_mult(b[2] - a[2], place);
                x = JO_DIV_BY_2(JO_3D_VERTEX_X(va) + JO_3D_VERTEX_X(vb));
                y = JO_DIV_BY_2(JO_3D_VERTEX_Y(va) + JO_3D_VERTEX_Y(vb));
                jo_3d_set_vertex(v, x, y, out[2], jo_3d_screen_code(x, y, c->right, c->bottom, c->guard));
                return;
            }
            while (limit > JO_3D_CUT_WORD)
            {
                error = JO_DIV_BY_16(error);
                limit = JO_DIV_BY_16(limit);
            }
            place += jo_fixed_mult(JO_FIXED_1 / 2 - place, jo_fixed_div((jo_fixed)(error - limit), (jo_fixed)limit));
            out[0] = a[0] + jo_fixed_mult(b[0] - a[0], place);
            out[1] = a[1] + jo_fixed_mult(b[1] - a[1], place);
            out[2] = a[2] + jo_fixed_mult(b[2] - a[2], place);
            jo_3d_project_points(v, (const jo_fixed (*)[3])out, 1, c->near_z, c->w, c->right, c->bottom, c->guard, c->pd);
            return;
        }
    }
    out[0] = a[0] + JO_DIV_BY_2(b[0] - a[0]);
    out[1] = a[1] + JO_DIV_BY_2(b[1] - a[1]);
    out[2] = a[2] + JO_DIV_BY_2(b[2] - a[2]);
    jo_3d_project_points(v, (const jo_fixed (*)[3])out, 1, c->near_z, c->w, c->right, c->bottom, c->guard, c->pd);
}

/** @brief Draw a cell of one column (or one line) of texels crossed over its width by the near plane, or that goes far
 *  outside of the screen that way: one quad from its 2 corners that can be drawn to where its 2 short edges leave the place
 *  where a point can be drawn (by the same plane: the near plane, or a side far from the screen), with its column of texels along it (stretched across: one texel). Cut in lines, each of
 *  its texels was crossed the same way and clipped on its own (about 6000 cycles each, 32 times for a wall along the view)
 *  @param cc The part
 *  @param view View space positions of its 4 corners
 *  @param corners Its 4 corners projected
 *  @param colors Gouraud colors of its 4 corners, JO_NULL: none
 *  @param c Its columns and its lines
 *  @param bad Its corners that can't be drawn: 2 of them, on the same long edge
 *  @param columns true: one column (the edges A-B and D-C are crossed), false: one line (A-D and B-C)
 *  @return 1: drawn, 0: the command table is full, -1: not drawn this way
 */
static int                                  jo_3d_emit_cell_across(jo_3d_cells * const cc, const jo_fixed view[4][3], jo_3d_vertex * const corners[4],
                                                                   const unsigned short * const colors, const jo_3d_cell * const c,
                                                                   const bool bad[4], const bool columns)
{
    static const unsigned char              role_u[4] = {0, 1, 1, 0};
    static const unsigned char              role_v[4] = {0, 0, 1, 1};
    const jo_3d_subdivision                 *s;
    jo_fixed                                points[2][3];
    jo_3d_vertex                            projected[2];
    jo_3d_vertex                            grown[4];
    jo_3d_vertex                            *quad[4];
    unsigned short                          quad_colors[4];
    jo_fixed                                t;
    unsigned int                            words;
    int                                     guard;
    int                                     width;
    int                                     height;
    int                                     pd;
    int                                     count;
    int                                     other;
    int                                     plane[2];
    int                                     i;
    int                                     k;

    s = cc->s;
    guard = jo_3d_texture_guard_band(s->ctx) - JO_3D_ACROSS_MARGIN;
    width = JO_MIN(JO_3D_CELL_LIMIT, JO_MIN(JO_3D_WINDOW_CX(s->w), s->right - JO_3D_WINDOW_CX(s->w)) + guard);
    height = JO_MIN(JO_3D_CELL_LIMIT, JO_MIN(JO_3D_WINDOW_CY(s->w), s->bottom - JO_3D_WINDOW_CY(s->w)) + guard);
    pd = jo_fixed2int(*s->ctx->projection_distance);
    JO_ZERO(count);
    for (JO_ZERO(i); i < 4; ++i)
    {
        quad[i] = corners[i];
        if (colors != JO_NULL)
            quad_colors[i] = colors[i];
        if (!bad[i])
            continue;
        // (the corner at the other end of its short edge)
        other = columns ? (i ^ 1) : (3 - i);
        t = jo_3d_across_reach(view[other], view[i], s->near_z, pd, width, height, &plane[count & 1]);
        // (its 2 short edges leave by the same plane: nothing of the cell is seen beyond it)
        if (t <= 0 || t >= JO_FIXED_1 || count >= 2 || (count == 1 && plane[1] != plane[0]))
            return (-1);
        for (JO_ZERO(k); k < 3; ++k)
            points[count][k] = view[other][k] + jo_fixed_mult(view[i][k] - view[other][k], t);
        // (on the near plane, as the clipping puts its points: the product can leave it just behind)
        points[count][2] = JO_MAX(points[count][2], s->near_z);
        if (colors != JO_NULL)
            quad_colors[i] = jo_3d_gouraud_color(colors, role_u[other] ? JO_FIXED_1 - (role_u[i] ? 0 : t) : (role_u[i] ? t : 0),
                                                 role_v[other] ? JO_FIXED_1 - (role_v[i] ? 0 : t) : (role_v[i] ? t : 0));
        quad[i] = &projected[count++];
    }
    if (count != 2)
        return (-1);
    jo_3d_project_points(projected, (const jo_fixed (*)[3])points, 2, s->near_z - 1, s->w, s->right, s->bottom,
                         jo_3d_texture_guard_band(s->ctx), *s->ctx->projection_distance);
    if ((projected[0].zc | projected[1].zc) & (JO_3D_CODE_NEAR | JO_3D_CODE_VIEW | JO_3D_CODE_GUARD))
        return (-1);
    if (jo_3d_cell_texture_words(s, cc->texture, cc->row, cc->th, cc->bits, c, true, &words) <= 0)
        return (-1);
    ++cc->drawn;
    if (cc->grow)
    {
        jo_3d_grow_cell(quad, grown);
        for (JO_ZERO(i); i < 4; ++i)
            quad[i] = &grown[i];
    }
    s->ctx->texture_words = words;
    i = jo_3d_emit_polygon_call(s->ctx, quad[0], quad[1], quad[2], quad[3], colors != JO_NULL ? quad_colors : JO_NULL, s->p, s->a,
                                s->commands, s->keys, s->reserved, s->used, s->light);
    s->ctx->texture_words = 0;
    return (i != 0 ? 1 : 0);
}

/** @brief Most cells drawn for a part (the next ones drawn with the clipping, see jo_3d_emit_cell_clipped()) */
# define JO_3D_CELL_MAX                     (64)
/** @brief Most cuts of a part (2 or 4 cells each, see jo_3d_emit_cell()) */
# define JO_3D_CELL_DEPTH                   (8)

static __attribute__((noinline)) bool       jo_3d_emit_part(const jo_3d_subdivision * const s, jo_3d_vertex * const v0, jo_3d_vertex * const v1,
                                                            jo_3d_vertex * const v2, jo_3d_vertex * const v3, const unsigned short * const colors);

static bool                                 jo_3d_emit_cell(jo_3d_cells * const cc, const jo_fixed view[4][3], jo_3d_vertex * const corners[4],
                                                            const unsigned short * const colors, const jo_3d_cell * const c, const int depth);

/** @brief Cut a cell into 2 or 4 cells (see jo_3d_emit_cell()): apart, most cells are drawn without the stack and the registers
 *  of a cut
 *  @param cut_u Cut along its columns
 *  @param cut_v Cut along its lines
 *  @return false if the command table is full
 */
static __attribute__((noinline)) bool       jo_3d_cut_cell(jo_3d_cells * const cc, const jo_fixed view[4][3], jo_3d_vertex * const corners[4],
                                                            const unsigned short * const colors, const jo_3d_cell * const c, const int depth,
                                                           const bool cut_u, const bool cut_v)
{
    const jo_3d_subdivision                 * const s = cc->s;
    jo_3d_vertex                            *child_corners[4];
    int                                     i;
    int                                     k;
    jo_fixed                                points[5][3];
    jo_fixed                                child_view[4][3];
    jo_3d_vertex                            projected[5];
    jo_3d_vertex                            *grid[9];
    jo_fixed                                (*grid_view[9])[3];
    unsigned short                          grid_colors[9];
    unsigned short                          child_colors[4];
    jo_3d_cell                              child;
    jo_fixed                                tu;
    jo_fixed                                tv;
    bool                                    half_u;
    bool                                    half_v;
    int                                     slot[5];
    int                                     count;
    int                                     mid_u;
    int                                     mid_v;
    int                                     j;

    // The cuts: columns wider than 8 at a multiple of 8, else in halves (the width of a texture of the VDP1 is a
    // multiple of 8 texels: a narrower piece has its texels repeated); lines in halves
    k = c->c1 - c->c0;
    mid_u = c->c0 + (k > 8 ? JO_MAX(8, JO_MULT_BY_8(JO_DIV_BY_8(JO_DIV_BY_2(k) + 4))) : JO_DIV_BY_2(k));
    if (mid_u >= c->c1)
        mid_u = c->c0 + 8;
    mid_v = c->r0 + JO_DIV_BY_2(c->r1 - c->r0);
    tu = JO_MULT_BY_2(mid_u - c->c0) == k ? JO_DIV_BY_2(JO_FIXED_1) : jo_fixed_div(jo_int2fixed(mid_u - c->c0), jo_int2fixed(k));
    tv = JO_MULT_BY_2(mid_v - c->r0) == c->r1 - c->r0 ? JO_DIV_BY_2(JO_FIXED_1) :
         jo_fixed_div(jo_int2fixed(mid_v - c->r0), jo_int2fixed(c->r1 - c->r0));
    // The new points: the middle of A-B (0), of B-C (1), of D-C (2), of A-D (3), of the cell (4). Only those of the cut
    // (2 of them for a cut one way: most cuts) are computed and projected
    JO_ZERO(count);
    JO_ZERO(slot[0]);
    JO_ZERO(slot[1]);
    JO_ZERO(slot[2]);
    JO_ZERO(slot[3]);
    JO_ZERO(slot[4]);
    if (cut_u)
    {
        jo_3d_cut_point(s->tiles, points[count], view[0], view[1], corners[0], corners[1], tu);
        jo_3d_cut_point(s->tiles, points[count + 1], view[3], view[2], corners[3], corners[2], tu);
        slot[0] = count;
        slot[2] = count + 1;
        count += 2;
    }
    if (cut_v)
    {
        jo_3d_cut_point(s->tiles, points[count], view[0], view[3], corners[0], corners[3], tv);
        jo_3d_cut_point(s->tiles, points[count + 1], view[1], view[2], corners[1], corners[2], tv);
        slot[3] = count;
        slot[1] = count + 1;
        count += 2;
    }
    jo_3d_project_points(projected, (const jo_fixed (*)[3])points, count, s->near_z, s->w, s->right, s->bottom,
                         jo_3d_texture_guard_band(s->ctx), *s->ctx->projection_distance);
    if (cut_u && cut_v)
    {
        jo_3d_cut_point(s->tiles, points[count], points[slot[3]], points[slot[1]], &projected[slot[3]], &projected[slot[1]], tu);
        jo_3d_project_points(&projected[count], (const jo_fixed (*)[3])&points[count], 1, s->near_z, s->w, s->right, s->bottom,
                             jo_3d_texture_guard_band(s->ctx), *s->ctx->projection_distance);
        slot[4] = count++;
    }
    // The 3 x 3 points (row x 3 + column) and their colors
    grid[0] = corners[0];
    grid[2] = corners[1];
    grid[8] = corners[2];
    grid[6] = corners[3];
    grid[1] = &projected[slot[0]];
    grid[5] = &projected[slot[1]];
    grid[7] = &projected[slot[2]];
    grid[3] = &projected[slot[3]];
    grid[4] = &projected[slot[4]];
    grid_view[0] = (jo_fixed (*)[3])view[0];
    grid_view[2] = (jo_fixed (*)[3])view[1];
    grid_view[8] = (jo_fixed (*)[3])view[2];
    grid_view[6] = (jo_fixed (*)[3])view[3];
    grid_view[1] = &points[slot[0]];
    grid_view[5] = &points[slot[1]];
    grid_view[7] = &points[slot[2]];
    grid_view[3] = &points[slot[3]];
    grid_view[4] = &points[slot[4]];
    if (colors != JO_NULL)
    {
        grid_colors[0] = colors[0];
        grid_colors[2] = colors[1];
        grid_colors[8] = colors[2];
        grid_colors[6] = colors[3];
        // (a cut in the middle: the mean of 2 or 4 colors, the same color as jo_3d_gouraud_color() without its products)
        half_u = tu == JO_DIV_BY_2(JO_FIXED_1);
        half_v = tv == JO_DIV_BY_2(JO_FIXED_1);
        if (cut_u)
        {
            grid_colors[1] = half_u ? jo_3d_edge_middle_color(colors, 0, 1) : jo_3d_gouraud_color(colors, tu, 0);
            grid_colors[7] = half_u ? jo_3d_edge_middle_color(colors, 3, 2) : jo_3d_gouraud_color(colors, tu, JO_FIXED_1);
        }
        if (cut_v)
        {
            grid_colors[3] = half_v ? jo_3d_edge_middle_color(colors, 0, 3) : jo_3d_gouraud_color(colors, 0, tv);
            grid_colors[5] = half_v ? jo_3d_edge_middle_color(colors, 1, 2) : jo_3d_gouraud_color(colors, JO_FIXED_1, tv);
        }
        if (cut_u && cut_v)
            grid_colors[4] = half_u && half_v ? jo_3d_middle_color(colors) : jo_3d_gouraud_color(colors, tu, tv);
    }
    // The cells: rows j, columns i of the cut (the corners of a cell: its 3 x 3 points)
    for (JO_ZERO(j); j < (cut_v ? 2 : 1); ++j)
        for (JO_ZERO(i); i < (cut_u ? 2 : 1); ++i)
        {
            // (the indexes of its corners A B C D in the 3 x 3 points: one column/row step of 1 or 2)
            int                         a;
            int                         du;
            int                         dv;

            du = cut_u ? 1 : 2;
            dv = cut_v ? 3 : 6;
            a = j * 3 + i;
            child_corners[0] = grid[a];
            child_corners[1] = grid[a + du];
            child_corners[2] = grid[a + du + dv];
            child_corners[3] = grid[a + dv];
            for (JO_ZERO(k); k < 3; ++k)
            {
                child_view[0][k] = (*grid_view[a])[k];
                child_view[1][k] = (*grid_view[a + du])[k];
                child_view[2][k] = (*grid_view[a + du + dv])[k];
                child_view[3][k] = (*grid_view[a + dv])[k];
            }
            if (colors != JO_NULL)
            {
                child_colors[0] = grid_colors[a];
                child_colors[1] = grid_colors[a + du];
                child_colors[2] = grid_colors[a + du + dv];
                child_colors[3] = grid_colors[a + dv];
            }
            child.c0 = (short)(i == 0 ? c->c0 : mid_u);
            child.c1 = (short)(i == 0 && cut_u ? mid_u : c->c1);
            child.r0 = (short)(j == 0 ? c->r0 : mid_v);
            child.r1 = (short)(j == 0 && cut_v ? mid_v : c->r1);
            if (!jo_3d_emit_cell(cc, (const jo_fixed (*)[3])child_view, child_corners, colors != JO_NULL ? child_colors : JO_NULL,
                                 &child, depth + 1))
                return (false);
        }
    return (true);
}

/** @brief The 4 edges of a part 1 pixel bigger (see jo_3d_grow_borders()) */
# define JO_3D_ALL_BORDERS                  (15u)

/** @brief Draw a cell of a part (see jo_3d_emit_cells()): not drawn behind the near plane or outside of a side of the
 *  screen; drawn as it is with its piece of the tile when its corners are on the screen or near it; else cut into 2 or 4
 *  cells between its corners on the screen and the others (the points of the cuts: the middles of the edges and of the cell
 *  in the view space)
 *  @param cc The part
 *  @param view View space positions of the 4 corners of the cell
 *  @param corners The 4 corners projected (with their codes)
 *  @param colors Gouraud colors of the 4 corners, JO_NULL: none
 *  @param c Columns and lines of the cell
 *  @param depth Cuts done
 *  @return false if the command table is full
 */
static bool                                 jo_3d_emit_cell(jo_3d_cells * const cc, const jo_fixed view[4][3], jo_3d_vertex * const corners[4],
                                                            const unsigned short * const colors, const jo_3d_cell * const c, const int depth)
{
    const jo_3d_subdivision                 *s;
    jo_3d_vertex                            *child_corners[4];
    jo_3d_vertex                            grown[4];
    unsigned int                            all;
    unsigned int                            any;
    unsigned int                            words;
    bool                                    bad[4];
    bool                                    cut_u;
    bool                                    cropped;
    bool                                    cut_v;
    int                                     words_state;
    int                                     limit;
    int                                     i;
    int                                     k;

    s = cc->s;
    all = (unsigned int)(corners[0]->zc & corners[1]->zc & corners[2]->zc & corners[3]->zc) & JO_3D_CODE_MASK;
    if (all & (JO_3D_CODE_SCREEN | JO_3D_CODE_NEAR))
        return (true);
    if (JO_3D_CODES_OVER_CORNER(any) && !(any & (JO_3D_CODE_NEAR | JO_3D_CODE_VIEW | JO_3D_CODE_GUARD)) &&
        jo_3d_misses_screen(corners, s->right, s->bottom))
        return (true);
    any = (unsigned int)(corners[0]->zc | corners[1]->zc | corners[2]->zc | corners[3]->zc) & JO_3D_CODE_MASK;
    // The corners that are not on the screen or near it: behind the near plane, far outside (the VDP1 spends its time on
    // the pixels out of the screen too)
    limit = JO_3D_CELL_LIMIT;
    for (JO_ZERO(i); i < 4; ++i)
        bad[i] = (JO_3D_VERTEX_CODE(corners[i]) & (JO_3D_CODE_NEAR | JO_3D_CODE_GUARD | JO_3D_CODE_VIEW)) != 0 ||
                 JO_ABS(JO_3D_VERTEX_X(corners[i]) - JO_3D_WINDOW_CX(s->w)) > limit ||
                 JO_ABS(JO_3D_VERTEX_Y(corners[i]) - JO_3D_WINDOW_CY(s->w)) > limit;
    cut_u = false;
    cut_v = false;
    words_state = 1;
    if (bad[0] || bad[1] || bad[2] || bad[3])
    {
        // (cut between the corners on the screen and the others: along the columns where they differ from A to B or
        // from D to C, along the lines from A to D or from B to C; all of them out: both ways)
        cut_u = bad[0] != bad[1] || bad[3] != bad[2] || (bad[0] && bad[1] && bad[2] && bad[3]);
        cut_v = bad[0] != bad[3] || bad[1] != bad[2] || (bad[0] && bad[1] && bad[2] && bad[3]);
        // (one column crossed over its width (from A-B to D-C), or one line: one quad, see jo_3d_emit_cell_across())
        if (c->c1 - c->c0 <= 1 && cut_u && !cut_v && !jo_3d_cell_edge_slides(cc, corners[bad[0] ? 1 : 0], corners[bad[0] ? 2 : 3]) &&
            (k = jo_3d_emit_cell_across(cc, view, corners, colors, c, bad, true)) >= 0)
            return (k != 0);
        if (c->r1 - c->r0 <= 1 && cut_v && !cut_u && !jo_3d_cell_edge_slides(cc, corners[bad[0] ? 3 : 0], corners[bad[0] ? 2 : 1]) &&
            (k = jo_3d_emit_cell_across(cc, view, corners, colors, c, bad, false)) >= 0)
            return (k != 0);
        if (c->c1 - c->c0 <= 1)
        {
            cut_v = cut_v || cut_u;
            cut_u = false;
        }
        if (c->r1 - c->r0 <= 1)
        {
            cut_u = cut_u || (cut_v && c->c1 - c->c0 > 1);
            cut_v = false;
        }
    }
    else if (jo_3d_cell_slides(cc, corners, &cut_u, &cut_v))
    {
        // (its texture slides with the perspective: cut along the edges whose depths change most)
        cut_u = cut_u && c->c1 - c->c0 > 1;
        cut_v = cut_v && c->r1 - c->r0 > 1;
    }
    if (!bad[0] && !bad[1] && !bad[2] && !bad[3] && !cut_u && !cut_v)
    {
        // (big and partly out of the screen: its lines out of it not drawn, as a part drawn whole)
        if ((any & JO_3D_CODE_SCREEN) && c->c0 == 0 && c->c1 == cc->texture->width && jo_3d_part_is_big(corners) &&
            jo_3d_crop_part(s, corners, colors, cc->texture, cc->row + (s->flip_y ? cc->th - c->r1 : c->r0), c->r1 - c->r0,
                            cc->grow ? JO_3D_ALL_BORDERS : 0u, &cropped))
        {
            ++cc->drawn;
            return (cropped);
        }
        words_state = jo_3d_cell_texture_words(s, cc->texture, cc->row, cc->th, cc->bits, c, false, &words);
        // (its piece bigger than a block: cut, its lines first)
        if (words_state == 0)
        {
            cut_v = c->r1 - c->r0 > 1;
            cut_u = !cut_v;
        }
    }
    if ((cut_u || cut_v) && depth < JO_3D_CELL_DEPTH && cc->drawn < JO_3D_CELL_MAX)
        return (jo_3d_cut_cell(cc, view, corners, colors, c, depth, cut_u, cut_v));
    // (a cell on the screen whose words are known, else its words now: the cuts are done)
    if (bad[0] || bad[1] || bad[2] || bad[3] || words_state == 0 || cut_u || cut_v)
        words_state = jo_3d_cell_texture_words(s, cc->texture, cc->row, cc->th, cc->bits, c, true, &words);
    ++cc->drawn;
    // A cell that can't be cut (a texel: one color), the last cells of a part, no block left: clipped
    if (bad[0] || bad[1] || bad[2] || bad[3] || words_state < 0)
    {
        // (clipped by the near plane only, and by the sides of the screen beyond the far corners: a corner near the screen
        // stays where it is, the VDP1 cuts the pixels out of the screen; clipped at the edge of the screen, it was rounded
        // inside and the pixel of the edge was not drawn)
        for (JO_ZERO(i); i < 4; ++i)
        {
            grown[i] = *corners[i];
            if (!bad[i])
                grown[i].zc &= ~(jo_fixed)JO_3D_CODE_SCREEN;
            child_corners[i] = &grown[i];
        }
        return (jo_3d_emit_cell_clipped(s, child_corners, view, any, colors, words));
    }
    // (1 pixel more on its edges: the cells next to it are cut in other places (T-junctions) or clipped, the VDP1 draws their
    // edges another way; not a half transparent polygon, the overlap would be seen)
    for (JO_ZERO(i); i < 4; ++i)
        child_corners[i] = corners[i];
    if (cc->grow)
    {
        jo_3d_grow_cell(child_corners, grown);
        for (JO_ZERO(i); i < 4; ++i)
            child_corners[i] = &grown[i];
    }
    s->ctx->texture_words = words;
    i = s->fast ? jo_3d_emit_part(s, child_corners[0], child_corners[1], child_corners[2], child_corners[3], colors) :
        jo_3d_emit_polygon_call(s->ctx, child_corners[0], child_corners[1], child_corners[2], child_corners[3], colors, s->p,
                                s->a, s->commands, s->keys, s->reserved, s->used, s->light);
    s->ctx->texture_words = 0;
    return (i != 0);
}

/** @brief Draw a part of a subdivided polygon that crosses the near plane or goes far outside of the screen in cells, each
 *  one with exactly its piece of the tile (see jo_3d_emit_cell()). A part clipped and drawn with the whole tile on each of
 *  its pieces had its texture turned and fanned out near the camera
 *  @param s Subdivided polygon
 *  @param view View space positions of the 4 corners of the part (A: top left, B: top right, C: bottom right, D: bottom left)
 *  @param corners The 4 corners projected
 *  @param colors Gouraud colors of the 4 corners, JO_NULL: none
 *  @param texture Sprite of the tiles of the level (one under the other)
 *  @param row First line of the tile in the sprite
 *  @param th Lines of the tile
 *  @param grow The edges of the part 1 pixel bigger (not a half transparent polygon)
 *  @return 1: drawn, 0: the command table is full, -1: not drawn in cells (a width that is not a multiple of 8)
 */
static int                                  jo_3d_emit_cells(const jo_3d_subdivision * const s, const jo_fixed view[4][3],
                                                             jo_3d_vertex * const corners[4], const unsigned short * const colors,
                                                             const jo_texture_definition * const texture, const int row, const int th,
                                                             const bool grow)
{
    jo_3d_cells                             cc;
    jo_3d_cell                              c;
    int                                     line_bytes;

    if (JO_MOD_POW2(texture->width, 8) != 0 || th <= 0)
        return (-1);
    line_bytes = jo_3d_tile_line_bytes(texture);
    cc.s = s;
    cc.texture = texture;
    cc.row = row;
    cc.th = th;
    cc.bits = line_bytes == JO_MULT_BY_2(texture->width) ? 16 : (line_bytes == texture->width ? 8 : 4);
    cc.grow = grow;
    // (drawn in bands or as a grid: no tiles, see jo_3d_init_parts())
    cc.error = jo_3d_cut_limit(s->tiles);
    JO_ZERO(cc.drawn);
    c.c0 = 0;
    c.c1 = (short)texture->width;
    c.r0 = 0;
    c.r1 = (short)th;
    return (jo_3d_emit_cell(&cc, view, corners, colors, &c, 0) ? 1 : 0);
}

/** @brief Draw a part of a subdivided polygon with its tile of the texture. A part that crosses the near plane is drawn in
 *  2 x 2 smaller parts (the next level of tiles): the clipping by the near plane maps the whole tile on each piece of the
 *  part, only a small tile can be distorted this way (else the texture turns and twists near the camera)
 *  @param s Subdivided polygon
 *  @param view View space positions of the 4 corners (A: top left, B: top right, C: bottom right, D: bottom left)
 *  @param corners The 4 corners projected
 *  @param colors Gouraud colors of the 4 corners, JO_NULL: none
 *  @param level Level of the tiles (0: 2 x 2 tiles, 1: 4 x 4 tiles, 2 and 3: the finer tiles, see jo_3d_tile_level())
 *  @param ti Column of the tile (in the polygon)
 *  @param tj Line of the tile
 *  @param parent_edges Edges of the part on the edges of the part it was cut from (bit k: from the corner k to k + 1), 0: none
 *  @return false if the command table is full
 */
/** @brief jo_3d_emit_polygon() for a part of a subdivided polygon drawn as it is (see jo_3d_emit_tile_part()): the same
 *  command, for the usual case only (see jo_3d_subdivision.fast: one plane, textured by its tile, not lit, no mirror, no front
 *  layer, sorted on its center or on the key of the whole polygon), 6 arguments instead of 13 and none of the tests of the other
 *  cases (jo_3d_emit_polygon_call(): about 280 instructions, 610 cycles a part; 315 cycles here, Mednafen)
 *  @return false if the command table is full
 */
static __attribute__((noinline)) bool       jo_3d_emit_part(const jo_3d_subdivision * const s, jo_3d_vertex * const v0, jo_3d_vertex * const v1,
                                                            jo_3d_vertex * const v2, jo_3d_vertex * const v3, const unsigned short * const colors)
{
    jo_3d_cpu_context                       *ctx;
    const jo_3d_polygon_attribute           *a;
    jo_3d_command_word                      *words;
    volatile unsigned int                   *table;
    unsigned int                            pmod;
    unsigned int                            grda;
    unsigned int                            used;
    jo_fixed                                key;
    int                                     sort_key;
    int                                     cross;
    int                                     tri;
    int                                     index;
    int                                     x0;
    int                                     y0;
    int                                     x1;
    int                                     y1;
    int                                     x2;
    int                                     y2;
    int                                     x3;
    int                                     y3;

    ctx = s->ctx;
    a = s->a;
    used = *s->used;
    // (a polygon of the mean color of its texture, or the command table full: the general case)
    if (ctx->sliver_color != 0 || ctx->texture_words == 0 || used >= s->reserved)
        return (jo_3d_emit_polygon_call(ctx, v0, v1, v2, v3, colors, s->p, a, s->commands, s->keys, s->reserved, s->used, s->light));
    x0 = JO_3D_VERTEX_X(v0);
    y0 = JO_3D_VERTEX_Y(v0);
    x1 = JO_3D_VERTEX_X(v1);
    y1 = JO_3D_VERTEX_Y(v1);
    x2 = JO_3D_VERTEX_X(v2);
    y2 = JO_3D_VERTEX_Y(v2);
    x3 = JO_3D_VERTEX_X(v3);
    y3 = JO_3D_VERTEX_Y(v3);
    // Facing (see jo_3d_emit_polygon(): one plane, its 2 triangles facing away)
    cross = (x2 - x0) * (y3 - y1) - (x3 - x1) * (y2 - y0);
    if (cross < 0)
    {
        tri = (x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0);
        if (tri < 0 && cross < tri)
            return (true);
    }
#ifdef JO_COMPILE_WITH_3D_FOG_SUPPORT
    if (jo_3d_fog_culled(ctx->fog, v0, v1, v2, v3))
        return (true);
#endif
    // Sort key: the key of the whole polygon (JO_3D_SORT_MIN, JO_3D_SORT_MAX), else its center
    if (ctx->forced_key >= 0)
        key = ctx->forced_key;
    else
        key = (JO_DIV_BY_4(v0->zc) + JO_DIV_BY_4(v1->zc) + JO_DIV_BY_4(v2->zc) + JO_DIV_BY_4(v3->zc)) & ~JO_3D_CODE_MASK;
    if (key < *ctx->near_z)
        key = *ctx->near_z;
    ctx->previous_polygon_z = key;
    sort_key = JO_FIXED_TO_INT(key) + *ctx->depth_bias;
    s->keys[used] = sort_key < 0 ? 0 : (sort_key > JO_VDP1_MAX_KEY ? JO_VDP1_MAX_KEY : (unsigned short)sort_key);
    words = (jo_3d_command_word *)&s->commands[used];
    *s->used = used + 1;
    ++*ctx->displayed_polygon_count;
    pmod = a->draw_mode | ctx->clip_mode;
    if (a->sort & JO_3D_USE_TEXTURE)
        pmod |= __jo_3d_high_speed_shrink;
    // (the pre-clipping, see jo_3d_emit_polygon())
    if (ctx->clip_mode == 0)
    {
        const unsigned int                  area = ((unsigned int)__jo_vdp1_system_clip_right << 16) | (unsigned short)__jo_vdp1_system_clip_bottom;
        const unsigned int                  p0 = (unsigned int)v0->xy;
        const unsigned int                  p1 = (unsigned int)v1->xy;
        const unsigned int                  p2 = (unsigned int)v2->xy;
        const unsigned int                  p3 = (unsigned int)v3->xy;

        if (((p0 | p1 | p2 | p3 | (area - p0) | (area - p1) | (area - p2) | (area - p3)) & 0x80008000u) == 0)
            pmod |= JO_VDP1_PRE_CLIPPING_DISABLE;
    }
    grda = (pmod & JO_VDP1_COLOR_CALC_GOURAUD) ? (a->gouraud_table != 0 ? (unsigned short)(a->gouraud_table + ctx->gouraud_offset) : 0) : 0;
    // The gouraud table of the part (2 32 bits writes: an access to the VRAM is slow, the table is 8 bytes aligned)
    if (colors != JO_NULL && (index = jo_3d_clip_table(ctx)) >= 0)
    {
        table = (volatile unsigned int *)(JO_VDP1_VRAM + JO_VDP1_CLIP_GOURAUD_TABLE_OFFSET + JO_MULT_BY_8(index));
        table[0] = ((unsigned int)colors[0] << 16) | colors[1];
        table[1] = ((unsigned int)colors[2] << 16) | colors[3];
        grda = JO_DIV_BY_8(JO_VDP1_CLIP_GOURAUD_TABLE_OFFSET) + index;
    }
    // The tile (the VDP1 reads the lines of a texture flipped horizontally from their end: it would stop at the end codes)
    if ((a->direction & JO_VDP1_H_FLIP) && __jo_sprite_end_codes[a->texture_id])
        pmod |= JO_VDP1_END_CODE_DISABLE;
    words[0] = (unsigned int)(JO_VDP1_CMD_DISTORTED_SPRITE | (a->direction & JO_VDP1_DIRECTION_FLIP_MASK)) << 16;
    words[1] = (pmod << 16) | a->color;
    words[2] = ctx->texture_words;
    words[3] = (unsigned int)v0->xy;
    words[4] = (unsigned int)v1->xy;
    words[5] = (unsigned int)v2->xy;
    words[6] = (unsigned int)v3->xy;
    words[7] = grda << 16;
#ifdef JO_COMPILE_WITH_3D_FOG_SUPPORT
    if (ctx->fog->enabled)
    {
        const jo_3d_vertex                  *order[4];

        order[0] = v0;
        order[1] = v1;
        order[2] = v2;
        order[3] = v3;
        jo_3d_apply_fog(ctx, words, order, a);
    }
#endif
#ifdef JO_COMPILE_WITH_PROFILER_SUPPORT
    if (__jo_profile_pixels)
    {
        // (see jo_3d_emit_polygon())
        unsigned int                        texture_words;
        int                                 lines;
        int                                 width;

        texture_words = ctx->texture_words;
        lines = JO_MAX(JO_MAX(JO_ABS(x3 - x0), JO_ABS(y3 - y0)), JO_MAX(JO_ABS(x2 - x1), JO_ABS(y2 - y1)));
        width = JO_MAX(JO_MAX(JO_ABS(x1 - x0), JO_ABS(y1 - y0)), JO_MAX(JO_ABS(x2 - x3), JO_ABS(y2 - y3)));
        ctx->pixels += (JO_MAX(lines, (int)(texture_words & 0xFF)) + 1) * (JO_MAX(width, (int)JO_MULT_BY_8((texture_words >> 8) & 0x3F)) + 1);
    }
#endif
#ifdef JO_PC
    words[7] = (words[7] & 0xFFFF0000u) | __jo_pc_polygon(v0, v1, v2, v3);
#endif
    return (true);
}

/** @brief A part of a subdivided polygon not tested yet (see jo_3d_fine_part(), jo_3d_emit_tile_part()) */
# define JO_3D_PART_UNTESTED                (-1)
/** @brief A part drawn as one (see jo_3d_fine_part()) */
# define JO_3D_PART_WHOLE                   (0)
/** @brief A part distorted by the perspective: cut again with the finer tiles, else drawn in cells (see jo_3d_fine_part()) */
# define JO_3D_PART_SLIDES                  (1)

/** @brief How a part of a subdivided polygon is drawn: cut again (the finer tiles, see jo_3d_emit_tile()), in cells or as it
 *  is (without them, see jo_3d_emit_tile_part()) when it is distorted by the perspective as a polygon cut in parts
 *  (JO_3D_PART_SLIDES, see jo_3d_subdivision_level_unbudgeted()); as one part when the budget of the cuts is spent (see
 *  __jo_3d_subdivision_budget_more)
 *  @param cells Without the finer tiles: its corners all near the screen (a cell with a corner far outside is drawn with an
 *  approximate texture, see jo_3d_emit_cell())
 *  @return JO_3D_PART_WHOLE or JO_3D_PART_SLIDES
 */
static int                                  jo_3d_fine_part(const jo_3d_subdivision * const s, jo_3d_vertex * const corners[4],
                                                            const bool cells)
{
    int                                     xmin;
    int                                     xmax;
    int                                     ymin;
    int                                     ymax;
    int                                     size;
    int                                     limit;
    int                                     k;

    xmin = JO_3D_VERTEX_X(corners[0]);
    xmax = xmin;
    ymin = JO_3D_VERTEX_Y(corners[0]);
    ymax = ymin;
    for (k = 1; k < 4; ++k)
    {
        xmin = JO_MIN(xmin, JO_3D_VERTEX_X(corners[k]));
        xmax = JO_MAX(xmax, JO_3D_VERTEX_X(corners[k]));
        ymin = JO_MIN(ymin, JO_3D_VERTEX_Y(corners[k]));
        ymax = JO_MAX(ymax, JO_3D_VERTEX_Y(corners[k]));
    }
    if (cells && (xmin < JO_3D_WINDOW_CX(s->w) - JO_3D_CELL_LIMIT || xmax > JO_3D_WINDOW_CX(s->w) + JO_3D_CELL_LIMIT ||
                  ymin < JO_3D_WINDOW_CY(s->w) - JO_3D_CELL_LIMIT || ymax > JO_3D_WINDOW_CY(s->w) + JO_3D_CELL_LIMIT))
        return (JO_3D_PART_WHOLE);
    size = JO_MAX(xmax - xmin, ymax - ymin);
    limit = jo_3d_cut_limit(s->tiles);
    if (size >= JO_MULT_BY_2(limit) && jo_3d_quad_level(corners, limit, 2) != 0 &&
        !jo_3d_subdivision_spent(s->ctx, *s->used, corners))
        return (JO_3D_PART_SLIDES);
    return (JO_3D_PART_WHOLE);
}


/** @brief A part cut again for a distortion of its texture under the one of the sort (see JO_3D_SORT_ERROR): the parts cut from it
 *  get its key
 *  @return true if the key was set (the caller removes it after them)
 */
static bool                                 jo_3d_keep_part_key(const jo_3d_subdivision * const s, jo_3d_vertex * const corners[4],
                                                                const unsigned int any)
{
    if (s->ctx->forced_key >= 0 || (any & (JO_3D_CODE_NEAR | JO_3D_CODE_VIEW | JO_3D_CODE_GUARD)) ||
        jo_3d_quad_level(corners, JO_MULT_BY_4(jo_3d_sort_error(s->tiles)), 2) != 0)
        return (false);
    s->ctx->forced_key = jo_3d_center_key(corners[0]->zc, corners[1]->zc, corners[2]->zc, corners[3]->zc);
    return (true);
}

/** @brief The last level of jo_3d_emit_tile(): one part, with its tile of the texture (inlined in jo_3d_emit_subdivided_polygon()
 *  for the parts that don't cross the near plane: no call of the recursive jo_3d_emit_tile(), its big stack frame; the
 *  command itself by jo_3d_emit_polygon_call())
 *  @param any The outcodes of the corners (or)
 *  @param part How it is drawn at the last level (see jo_3d_fine_part()), JO_3D_PART_UNTESTED: tested here
 */
static  __jo_force_inline bool              jo_3d_emit_tile_part(const jo_3d_subdivision * const s, const jo_fixed view[4][3],
                                                                 jo_3d_vertex * const corners[4], const unsigned short * const colors,
                                                                 const int level, const int ti, const int tj, const unsigned int parent_edges,
                                                                 const unsigned int any, int part)
{
    const jo_texture_definition             *texture;
    jo_3d_vertex                            grown[4];
    unsigned int                            borders;
    bool                                    part_key;
    bool                                    result;
    int                                     n;
    int                                     th;
    int                                     tile;
    int                                     tx;
    int                                     ty;
    int                                     k;

    // Tile of the part: the back face of a dual plane polygon is mirrored (see jo_3d_emit_polygon()), the flips
    // (horizontal: 0x10, vertical: 0x20, see JO_VDP1_DIRECTION_FLIP_MASK)
    n = jo_3d_tiles_per_side(level);
    tx = s->flip_x ? n - 1 - ti : ti;
    ty = s->flip_y ? n - 1 - tj : tj;
    // The last level crosses the near plane or goes far outside of the screen, or the perspective slides its texture: in
    // cells, each one with its piece of the tile (see jo_3d_emit_cells()). (a texture with its tiles asked for has no finer
    // tiles)
    if (part == JO_3D_PART_UNTESTED)
        part = !(any & (JO_3D_CODE_NEAR | JO_3D_CODE_GUARD)) && level + 1 >= JO_3D_TILE_LEVEL_COUNT(s->tiles) && !s->triangle ?
               jo_3d_fine_part(s, corners, true) : JO_3D_PART_WHOLE;
    if (((any & (JO_3D_CODE_NEAR | JO_3D_CODE_GUARD)) || part == JO_3D_PART_SLIDES) && !s->triangle)
    {
        // (the tiles of the level are one under the other in a sprite)
        texture = jo_3d_tile_level(s->tiles, level, &th, &k);
        tile = k + ty * n + tx;
        part_key = jo_3d_keep_part_key(s, corners, any);
        k = jo_3d_emit_cells(s, view, corners, colors, texture, tile * th, th, !jo_3d_reads_frame_buffer(s->a->draw_mode));
        if (part_key)
            s->ctx->forced_key = -1;
        if (k >= 0)
            return (k != 0);
    }
    s->ctx->texture_words = s->tile_words[level] + (unsigned int)(ty * n + tx) * s->tile_step[level];
    if (!(any & (JO_3D_CODE_NEAR | JO_3D_CODE_GUARD)))
    {
        // (1 pixel more on the edges of a smaller part on the edges of its parent only (T-junctions with the parts next to it:
        // the background was seen between them), see jo_3d_grow_borders(); not the half transparent polygons: the overlap
        // would be seen. Not the edges of the polygon: 1 pixel bigger, a wall cut for its light was 1 pixel higher over the ceiling, and lower where
        // the parts of the ceiling were drawn after it: its edge moved in steps while its lamp pulsed)
        borders = parent_edges;
        if (jo_3d_reads_frame_buffer(s->a->draw_mode))
            JO_ZERO(borders);
        // A big part partly out of the screen: cut along the lines of its tile where it leaves the screen (see
        // JO_3D_CROP_EXTENT)
        if ((any & JO_3D_CODE_SCREEN) && !s->triangle && jo_3d_part_is_big(corners))
        {
            texture = jo_3d_tile_level(s->tiles, level, &th, &k);
            if (jo_3d_crop_part(s, corners, colors, texture, (k + ty * n + tx) * th, th, borders, &result))
                return (result);
        }
        if (borders == 0)
            result = s->fast ? jo_3d_emit_part(s, corners[0], corners[1], corners[2], corners[3], colors) :
                     jo_3d_emit_polygon_call(s->ctx, corners[0], corners[1], corners[2], corners[3], colors, s->p, s->a, s->commands,
                                             s->keys, s->reserved, s->used, s->light);
        else
        {
            jo_3d_grow_borders(corners, grown, borders);
            result = s->fast ? jo_3d_emit_part(s, &grown[0], &grown[1], &grown[2], &grown[3], colors) :
                     jo_3d_emit_polygon_call(s->ctx, &grown[0], &grown[1], &grown[2], &grown[3], colors, s->p, s->a, s->commands,
                                             s->keys, s->reserved, s->used, s->light);
        }
    }
    else
        result = jo_3d_emit_clipped_polygon(s->ctx, corners, view, any, s->near_z, s->w, s->right, s->bottom, s->p, s->a, colors,
                                            s->commands, s->keys, s->reserved, s->used, s->light, s->context);
    s->ctx->texture_words = 0;
    return (result);
}

static bool                                 jo_3d_emit_tile(const jo_3d_subdivision * const s, const jo_fixed view[4][3],
                                                            jo_3d_vertex * const corners[4], const unsigned short * const colors,
                                                            const int level, const int ti, const int tj, const unsigned int parent_edges)
{
    jo_fixed                                points[3][3][3];
    jo_3d_cut_view                          cut;
    jo_3d_vertex                            projected[3][3];
    unsigned short                          point_colors[3][3];
    unsigned short                          part_colors[4];
    jo_fixed                                child[4][3];
    jo_3d_vertex                            *child_corners[4];
    bool                                    parent_key;
    unsigned int                            all;
    unsigned int                            any;
    int                                     i;
    int                                     j;
    int                                     k;

    all = (unsigned int)(corners[0]->zc & corners[1]->zc & corners[2]->zc & corners[3]->zc) & JO_3D_CODE_MASK;
    if (all & (JO_3D_CODE_SCREEN | JO_3D_CODE_NEAR))
        return (true);
    any = (unsigned int)(corners[0]->zc | corners[1]->zc | corners[2]->zc | corners[3]->zc) & JO_3D_CODE_MASK;
    if (JO_3D_CODES_OVER_CORNER(any) && !(any & (JO_3D_CODE_NEAR | JO_3D_CODE_VIEW | JO_3D_CODE_GUARD)) &&
        jo_3d_misses_screen(corners, s->right, s->bottom))
        return (true);
    // (a part that crosses the near plane or goes far outside of the screen: smaller parts, the last level is drawn
    // in cells, each one with its piece of the tile, see jo_3d_emit_cells(). A part distorted by
    // the perspective: smaller parts too at every level, see jo_3d_fine_part())
    if (level + 1 < JO_3D_TILE_LEVEL_COUNT(s->tiles) &&
        ((any & (JO_3D_CODE_NEAR | JO_3D_CODE_GUARD)) ||
         jo_3d_fine_part(s, corners, false) != JO_3D_PART_WHOLE))
    {
        parent_key = jo_3d_keep_part_key(s, corners, any);
        // The 3 x 3 points of the 4 smaller parts (the middles of the edges and of the part)
        for (JO_ZERO(k); k < 3; ++k)
        {
            points[0][0][k] = view[0][k];
            points[0][2][k] = view[1][k];
            points[2][2][k] = view[2][k];
            points[2][0][k] = view[3][k];
        }
        jo_3d_set_cut_view(&cut, s->ctx, s->tiles, s->w, s->near_z, s->right, s->bottom);
        projected[0][0] = *corners[0];
        projected[0][2] = *corners[1];
        projected[2][2] = *corners[2];
        projected[2][0] = *corners[3];
        jo_3d_cut_middle(&cut, points[0][1], &projected[0][1], view[0], view[1], corners[0], corners[1]);
        jo_3d_cut_middle(&cut, points[2][1], &projected[2][1], view[3], view[2], corners[3], corners[2]);
        jo_3d_cut_middle(&cut, points[1][0], &projected[1][0], view[0], view[3], corners[0], corners[3]);
        jo_3d_cut_middle(&cut, points[1][2], &projected[1][2], view[1], view[2], corners[1], corners[2]);
        jo_3d_cut_middle(&cut, points[1][1], &projected[1][1], points[1][0], points[1][2], &projected[1][0], &projected[1][2]);
        if (colors != JO_NULL)
            for (JO_ZERO(j); j < 3; ++j)
                for (JO_ZERO(i); i < 3; ++i)
                    point_colors[j][i] = jo_3d_gouraud_color(colors, JO_FIXED_1 * i / 2, JO_FIXED_1 * j / 2);
        for (JO_ZERO(j); j < 2; ++j)
            for (JO_ZERO(i); i < 2; ++i)
            {
                // A part outside of a side of the screen or behind the near plane: nothing to draw (the test at the start of
                // this function, without the call)
                if ((unsigned int)(projected[j][i].zc & projected[j][i + 1].zc & projected[j + 1][i + 1].zc & projected[j + 1][i].zc) &
                    JO_3D_CODE_MASK & (JO_3D_CODE_SCREEN | JO_3D_CODE_NEAR))
                    continue;
                for (JO_ZERO(k); k < 3; ++k)
                {
                    child[0][k] = points[j][i][k];
                    child[1][k] = points[j][i + 1][k];
                    child[2][k] = points[j + 1][i + 1][k];
                    child[3][k] = points[j + 1][i][k];
                }
                child_corners[0] = &projected[j][i];
                child_corners[1] = &projected[j][i + 1];
                child_corners[2] = &projected[j + 1][i + 1];
                child_corners[3] = &projected[j + 1][i];
                if (colors != JO_NULL)
                {
                    part_colors[0] = point_colors[j][i];
                    part_colors[1] = point_colors[j][i + 1];
                    part_colors[2] = point_colors[j + 1][i + 1];
                    part_colors[3] = point_colors[j + 1][i];
                }
                // (the edges of the part on the edges of its parent: the parts next to it are not cut, see below)
                if (!jo_3d_emit_tile(s, (const jo_fixed (*)[3])child, child_corners, colors != JO_NULL ? part_colors : JO_NULL,
                                     level + 1, JO_MULT_BY_2(ti) + i, JO_MULT_BY_2(tj) + j,
                                     (j == 0 ? 1u : 0u) | (i == 1 ? 2u : 0u) | (j == 1 ? 4u : 0u) | (i == 0 ? 8u : 0u)))
                    return (false);
            }
        if (parent_key)
            s->ctx->forced_key = -1;
        return (true);
    }
    return (jo_3d_emit_tile_part(s, view, corners, colors, level, ti, tj, parent_edges, any, JO_3D_PART_UNTESTED));
}

/** @brief Gouraud colors of a row of the points of a subdivided polygon (see jo_3d_emit_subdivided_polygon())
 *  @param row Output: the colors of the n + 1 points of the row
 *  @param table Gouraud colors of the 4 vertices (A: top left, B: top right, C: bottom right, D: bottom left)
 *  @param flat The same color for the 4 vertices
 *  @param t Position of the row (0: the edge A B, 1: the edge D C)
 *  @param step Distance between 2 points (1 / n)
 *  @param n Parts per side
 *  @param j Row
 *  @remarks The 2 edges (vertices 0 to 3 and 1 to 2) at t, then between them at u, a sum: the color of the point i (8 bits
 *  weights) is (left x (256 - wu) + right x wu + 1 / 2) >> 16 = (left x 256 + 1 / 2 + i x (right - left) x wu step) >> 16 (the
 *  same result as jo_3d_gouraud_color(): the bilinear weights are the products of these, no multiplication a point)
 *  @remarks Not inlined: in the big jo_3d_emit_subdivided_polygon(), its sums were kept on the stack (a store to the memory
 *  each, the cache writes through)
 */
static  __attribute__((noinline)) void      jo_3d_subdivision_row_colors(unsigned short * const row, const unsigned short * const table,
                                                                         const bool flat, const jo_fixed t, const jo_fixed step,
                                                                         const int n, const int j)
{
    unsigned int                            msb;
    int                                     left0;
    int                                     left1;
    int                                     left2;
    int                                     delta0;
    int                                     delta1;
    int                                     delta2;
    int                                     wu;
    int                                     wv;
    int                                     i;

    if (flat)
    {
        for (JO_ZERO(i); i <= n; ++i)
            row[i] = table[0];
        return;
    }
    // (constant shifts: the SH-2 has no barrel shifter)
    wv = (int)((unsigned int)t >> 8);
    wu = (int)((unsigned int)step >> 8);
    left0 = (table[0] & JO_3D_RGB_COMPONENT_MASK) * (256 - wv) + (table[3] & JO_3D_RGB_COMPONENT_MASK) * wv;
    left1 = ((table[0] >> 5) & JO_3D_RGB_COMPONENT_MASK) * (256 - wv) + ((table[3] >> 5) & JO_3D_RGB_COMPONENT_MASK) * wv;
    left2 = ((table[0] >> 10) & JO_3D_RGB_COMPONENT_MASK) * (256 - wv) + ((table[3] >> 10) & JO_3D_RGB_COMPONENT_MASK) * wv;
    delta0 = ((table[1] & JO_3D_RGB_COMPONENT_MASK) * (256 - wv) + (table[2] & JO_3D_RGB_COMPONENT_MASK) * wv - left0) * wu;
    delta1 = ((((table[1] >> 5) & JO_3D_RGB_COMPONENT_MASK) * (256 - wv) + ((table[2] >> 5) & JO_3D_RGB_COMPONENT_MASK) * wv) - left1) * wu;
    delta2 = ((((table[1] >> 10) & JO_3D_RGB_COMPONENT_MASK) * (256 - wv) + ((table[2] >> 10) & JO_3D_RGB_COMPONENT_MASK) * wv) - left2) * wu;
    left0 = JO_MULT_BY_256(left0) + JO_DIV_BY_2(JO_FIXED_1);
    left1 = JO_MULT_BY_256(left1) + JO_DIV_BY_2(JO_FIXED_1);
    left2 = JO_MULT_BY_256(left2) + JO_DIV_BY_2(JO_FIXED_1);
    msb = table[0] & JO_COLOR_SATURN_MSB;
    for (JO_ZERO(i); i <= n; ++i)
    {
        row[i] = (unsigned short)(msb | (unsigned int)(left0 >> 16) | ((unsigned int)(left1 >> 16) << 5) | ((unsigned int)(left2 >> 16) << 10));
        left0 += delta0;
        left1 += delta1;
        left2 += delta2;
    }
    // (a corner: its color as it is, see jo_3d_gouraud_color())
    if (j == 0)
    {
        row[0] = table[0];
        row[n] = table[1];
    }
    else if (j == n)
    {
        row[0] = table[3];
        row[n] = table[2];
    }
}

/** @brief The points of a row of a subdivided polygon, one coordinate: from start to start + d at i x step, step = 1 / n
 *  (n: 2 or 4), the same values as start + jo_fixed_mult(d, i x step) without the products
 *  @param row The n + 1 points of the row (output: the coordinate k)
 *  @remarks jo_fixed_mult(d, i x JO_FIXED_1 / 4) is d x i / 4 rounded down (the 64 bits product is exact): d >> 2 (shifted
 *  as a signed value: rounded down), d >> 1, d - ceil(d / 4) (d - (d >> 2) - 1 when d is not a multiple of 4), d. In the
 *  big jo_3d_emit_subdivided_polygon(), the compiler made 64 bits sums of the products, kept on the stack: about 30
 *  instructions a point
 */
static  __jo_force_inline void              jo_3d_subdivision_row_coordinate(jo_fixed (* const row)[3], const int k, const jo_fixed start,
                                                                             const jo_fixed d, const int n)
{
    jo_fixed                                quarter;

    row[0][k] = start;
    if (n == 4)
    {
        quarter = d >> 2;
        row[1][k] = start + quarter;
        row[2][k] = start + (d >> 1);
        row[3][k] = start + (d - quarter - ((d & 3) != 0 ? 1 : 0));
        row[4][k] = start + d;
    }
    else
    {
        row[1][k] = start + (d >> 1);
        row[2][k] = start + d;
    }
}

/** @brief Check if a polygon is seen from its back (its view space positions): the normal (the cross product of the diagonals)
 *  away from the camera (front faces are clockwise on the screen; reversed in a mirror)
 */
static bool                                 jo_3d_view_back_face(const jo_3d_cpu_context * const ctx, const jo_fixed (* const view)[3])
{
    long long                               facing;
    jo_fixed                                d1[3];
    jo_fixed                                d2[3];
    int                                     k;

    for (JO_ZERO(k); k < 3; ++k)
    {
        // (shifted before the difference: 2 corners far on both sides of the camera overflowed)
        d1[k] = (view[2][k] >> 4) - (view[0][k] >> 4);
        d2[k] = (view[3][k] >> 4) - (view[1][k] >> 4);
    }
    // (a big polygon: its diagonals smaller, the product overflowed 64 bits above about 1300 world units for the size and
    // the distance. A small polygon keeps all the bits: a back face of a few units was seen as a front face)
    for (JO_ZERO(k); k < 3 && (JO_ABS(d1[0]) | JO_ABS(d1[1]) | JO_ABS(d1[2]) | JO_ABS(d2[0]) | JO_ABS(d2[1]) | JO_ABS(d2[2])) >= (1 << 18); ++k)
    {
        d1[0] >>= 4; d1[1] >>= 4; d1[2] >>= 4;
        d2[0] >>= 4; d2[1] >>= 4; d2[2] >>= 4;
    }
    // (jo_shift_right8(): the same shift, not 3 calls of libgcc, ___ashiftrt_r4_8)
    facing = (long long)((long long)d1[1] * d2[2] - (long long)d1[2] * d2[1]) * jo_shift_right8(view[0][0]) +
             (long long)((long long)d1[2] * d2[0] - (long long)d1[0] * d2[2]) * jo_shift_right8(view[0][1]) +
             (long long)((long long)d1[0] * d2[1] - (long long)d1[1] * d2[0]) * jo_shift_right8(view[0][2]);
    return (ctx->mirror ? facing > 0 : facing < 0);
}

/** @brief The most parts per side of a polygon drawn in parts (see jo_3d_emit_subdivided_polygon()) */
# define JO_3D_SUBDIVISION_PARTS            (4)
/** @brief The points of a row of a polygon cut for its light only (see jo_3d_light_detail_level()): on the screen, where the
 *  VDP1 puts them when it draws the polygon as one (between its edges A D and B C at j / n, then along the row; the
 *  texture of the parts is the texture of the whole polygon, no perspective. No projection, no division)
 *  @param row The n + 1 points of the row (output)
 *  @param v The vertices of the polygon (all on the screen)
 *  @param j Row
 *  @param n Parts per side (2 or 4)
 */
static __attribute__((noinline)) void       jo_3d_light_parts_row(jo_3d_vertex * const row, jo_3d_vertex * const v[4], const int j, const int n)
{
    jo_fixed                                t;
    jo_fixed                                z0;
    jo_fixed                                z1;
    int                                     x0;
    int                                     x1;
    int                                     y0;
    int                                     y1;
    int                                     i;

    t = (n == JO_3D_SUBDIVISION_PARTS ? JO_FIXED_1 / JO_3D_SUBDIVISION_PARTS : JO_FIXED_1 / 2) * j;
    x0 = JO_3D_VERTEX_X(v[0]) + jo_fixed2int(jo_fixed_mult(jo_int2fixed(JO_3D_VERTEX_X(v[3]) - JO_3D_VERTEX_X(v[0])), t) + JO_FIXED_1_DIV_2);
    y0 = JO_3D_VERTEX_Y(v[0]) + jo_fixed2int(jo_fixed_mult(jo_int2fixed(JO_3D_VERTEX_Y(v[3]) - JO_3D_VERTEX_Y(v[0])), t) + JO_FIXED_1_DIV_2);
    x1 = JO_3D_VERTEX_X(v[1]) + jo_fixed2int(jo_fixed_mult(jo_int2fixed(JO_3D_VERTEX_X(v[2]) - JO_3D_VERTEX_X(v[1])), t) + JO_FIXED_1_DIV_2);
    y1 = JO_3D_VERTEX_Y(v[1]) + jo_fixed2int(jo_fixed_mult(jo_int2fixed(JO_3D_VERTEX_Y(v[2]) - JO_3D_VERTEX_Y(v[1])), t) + JO_FIXED_1_DIV_2);
    z0 = JO_3D_VERTEX_Z(v[0]) + jo_fixed_mult(JO_3D_VERTEX_Z(v[3]) - JO_3D_VERTEX_Z(v[0]), t);
    z1 = JO_3D_VERTEX_Z(v[1]) + jo_fixed_mult(JO_3D_VERTEX_Z(v[2]) - JO_3D_VERTEX_Z(v[1]), t);
    for (JO_ZERO(i); i <= n; ++i)
    {
        t = (n == JO_3D_SUBDIVISION_PARTS ? JO_FIXED_1 / JO_3D_SUBDIVISION_PARTS : JO_FIXED_1 / 2) * i;
        row[i].xy = JO_3D_PACK_XY(x0 + jo_fixed2int(jo_fixed_mult(jo_int2fixed(x1 - x0), t) + JO_FIXED_1_DIV_2),
                                  y0 + jo_fixed2int(jo_fixed_mult(jo_int2fixed(y1 - y0), t) + JO_FIXED_1_DIV_2));
        // (in the polygon, all on the screen: no outcode)
        row[i].zc = (z0 + jo_fixed_mult(z1 - z0, t)) & ~(jo_fixed)JO_3D_CODE_MASK;
    }
    // (the corners as they are: the same as the polygons next to it)
    if (j == 0 || j == n)
    {
        row[0] = *v[j == 0 ? 0 : 3];
        row[n] = *v[j == 0 ? 1 : 2];
    }
}

/** @brief The points of a line of the cuts of a polygon between its 2 ends (see jo_3d_cut_middle()): its middle, then the
 *  middles of its halves
 *  @param view The n + 1 points (view space), the first and the last ones known
 *  @param v The n + 1 points projected, the first and the last ones known
 *  @param n Parts (2 or 4)
 */
static void                                 jo_3d_cut_line(const jo_3d_cut_view * const c, jo_fixed (* const view)[3], jo_3d_vertex * const v,
                                                           const int n)
{
    const int                               half = JO_DIV_BY_2(n);

    jo_3d_cut_middle(c, view[half], &v[half], view[0], view[n], &v[0], &v[n]);
    if (n == 2)
        return;
    jo_3d_cut_middle(c, view[1], &v[1], view[0], view[2], &v[0], &v[2]);
    jo_3d_cut_middle(c, view[3], &v[3], view[2], view[4], &v[2], &v[4]);
}

/** @brief The parts per side of a polygon that are sorted on their own depths (see JO_3D_SORT_ERROR): the others keep the key of the
 *  one they are cut from
 *  @param v The 4 vertices, all projected
 *  @param n Parts per side of its texture
 *  @return 0: the key of the whole polygon, 2 or n
 */
static int                                  jo_3d_sort_parts(jo_3d_vertex * const v[4], const jo_3d_texture_tiles * const tiles, const int n)
{
    int                                     x[4];
    int                                     y[4];
    int                                     k;

    if (!(tiles->levels & JO_3D_TILES_WHOLE_SORT))
        return (jo_3d_quad_level(v, JO_MULT_BY_2(jo_3d_sort_error(tiles)), n));
    if (((v[0]->zc | v[1]->zc | v[2]->zc | v[3]->zc) & JO_3D_CODE_SCREEN) == 0)
        return (0);
    for (JO_ZERO(k); k < 4; ++k)
    {
        x[k] = JO_3D_VERTEX_X(v[k]);
        y[k] = JO_3D_VERTEX_Y(v[k]);
    }
    return (jo_3d_is_mostly_out_of_screen(JO_MIN(JO_MIN(x[0], x[1]), JO_MIN(x[2], x[3])), JO_MIN(JO_MIN(y[0], y[1]), JO_MIN(y[2], y[3])),
                                          JO_MAX(JO_MAX(x[0], x[1]), JO_MAX(x[2], x[3])), JO_MAX(JO_MAX(y[0], y[1]), JO_MAX(y[2], y[3])),
                                          __jo_vdp1_system_clip_right, __jo_vdp1_system_clip_bottom) ? 2 : 0);
}

/** @brief Draw a textured polygon near the camera in n x n parts, each part with its tile of the texture: the distortion
 *  of the texture (the VDP1 maps it without perspective) and of the clipping by the near plane stays small, the parts
 *  are sorted with their own depth
 *  @return false if the command table is full
 */
#ifdef JO_TEST_SUBDIVISION_COUNT
int                                         __jo_test_subdivision_commands[2];
#endif

static bool                                 jo_3d_emit_subdivided_polygon(jo_3d_cpu_context * const ctx, jo_3d_vertex * const v[4], const int n,
                                                                          const jo_fixed near_z,
                                                                          const jo_vdp1_window * const w, const int right, const int bottom,
                                                                          const jo_3d_polygon * const p, const jo_3d_polygon_attribute * const a,
                                                                          jo_vdp1_command * const commands, unsigned short * const keys,
                                                                          const unsigned int reserved, unsigned int * const used,
                                                                          jo_3d_light_context * const light, jo_3d_clip_context * const context)
{
    jo_3d_vertex                            grid[5][5];
    jo_fixed                                grid_view[5][5][3];
    jo_fixed                                corner_view[4][3];
    jo_3d_subdivision                       s;
    unsigned short                          colors[5][5];
    unsigned short                          table[4];
    unsigned short                          part_colors[4];
    jo_fixed                                view[4][3];
    jo_fixed                                step;
    jo_fixed                                t;
    jo_3d_cut_view                          cut;
    jo_fixed                                sides[2][JO_3D_SUBDIVISION_PARTS + 1][3];
    jo_3d_vertex                            side_vertices[2][JO_3D_SUBDIVISION_PARTS + 1];
    jo_3d_vertex                            *corners[4];
    const jo_3d_vertex                      *corner_first;
    bool                                    gouraud;
    bool                                    flat;
    bool                                    mirrored;
    bool                                    result;
    bool                                    fine;
    unsigned int                            any;
    const jo_texture_definition             *texture;
    unsigned char                           parts[4 * 4];
    bool                                    own_keys;
    int                                     sort_parts;
    int                                     part;
    int                                     guard;
    int                                     visible;
    int                                     m;
    int                                     th;
    int                                     i;
    int                                     j;
    int                                     k;

    // View space positions of the 4 vertices
    jo_3d_ready_clip_context(ctx, w, right, bottom, context);
    for (JO_ZERO(k); k < 4; ++k)
        jo_3d_vertex_view(ctx, v[k], w, context->inverse_pd, view[k]);
    // Outside of the view: the 4 vertices beyond the same side of the pyramid of the view (behind the camera too: the
    // planes go through the camera). A polygon that crosses the near plane under the camera (the ground) is not drawn in
    // parts for nothing (each part costs about 25 microseconds)
    {
        unsigned int                        all_sides;
        unsigned int                        outside;

        all_sides = 0xF;
        for (JO_ZERO(k); k < 4 && all_sides != 0; ++k)
        {
            JO_ZERO(outside);
            if (view[k][0] < -jo_fixed_mult(view[k][2], context->planes[0]))
                outside |= 1;
            if (view[k][0] > jo_fixed_mult(view[k][2], context->planes[1]))
                outside |= 2;
            if (view[k][1] < -jo_fixed_mult(view[k][2], context->planes[2]))
                outside |= 4;
            if (view[k][1] > jo_fixed_mult(view[k][2], context->planes[3]))
                outside |= 8;
            all_sides &= outside;
        }
        if (all_sides != 0)
            return (true);
    }
    // Facing: the normal (cross product of the diagonals) toward the camera (front faces are clockwise on the screen)
    mirrored = jo_3d_view_back_face(ctx, (const jo_fixed (*)[3])view);
    if (mirrored && a->plane == JO_3D_SINGLE_PLANE)
        return (true);
    // Gouraud colors of the corners
    gouraud = (a->draw_mode & JO_VDP1_COLOR_CALC_GOURAUD) != 0;
    if (gouraud)
    {
        jo_3d_read_gouraud_table((unsigned short)(a->gouraud_table + ctx->gouraud_offset), table);
    }
    // The same color for the 4 vertices: nothing to interpolate
    flat = !gouraud || (table[0] == table[1] && table[0] == table[2] && table[0] == table[3]);
    // Points of the grid: bilinear interpolation of the 4 vertices (A: top left, B: top right, C: bottom right, D: bottom left)
    step = n == 4 ? JO_FIXED_1 / 4 : JO_FIXED_1 / 2;
    guard = jo_3d_texture_guard_band(ctx);
    jo_3d_set_cut_view(&cut, ctx, jo_3d_tiles_of(a->texture_id), w, near_z, right, bottom);
    if (!ctx->light_parts)
        for (JO_ZERO(i); i < 2; ++i)
        {
            for (JO_ZERO(j); j < 2; ++j)
            {
                corner_first = v[i == 0 ? (j == 0 ? 0 : 3) : (j == 0 ? 1 : 2)];
                for (JO_ZERO(k); k < 3; ++k)
                    sides[i][j * n][k] = view[i == 0 ? (j == 0 ? 0 : 3) : (j == 0 ? 1 : 2)][k];
                // (the corners of the polygon as they are on the screen, the same as for the polygons next to it: projected again,
                // a corner was rounded 2 pixels away from the corner of the next polygon, a hole between them)
                if (!(corner_first->zc & (JO_3D_CODE_NEAR | JO_3D_CODE_VIEW)))
                    jo_3d_copy_texture_vertex(&side_vertices[i][j * n], corner_first, right, bottom, guard);
                else
                    jo_3d_project_points(&side_vertices[i][j * n], (const jo_fixed (*)[3])&sides[i][j * n], 1, near_z, w, right, bottom, guard,
                                         *ctx->projection_distance);
            }
            jo_3d_cut_line(&cut, sides[i], side_vertices[i], n);
        }
    for (JO_ZERO(j); j <= n; ++j)
    {
        t = step * j;
        // (cut for its light only: on the screen, see jo_3d_light_parts_row())
        if (ctx->light_parts)
        {
            jo_3d_light_parts_row(grid[j], v, j, n);
            if (gouraud)
                jo_3d_subdivision_row_colors(colors[j], table, flat, t, step, n, j);
            continue;
        }
        for (JO_ZERO(k); k < 3; ++k)
        {
            grid_view[j][0][k] = sides[0][j][k];
            grid_view[j][n][k] = sides[1][j][k];
        }
        grid[j][0] = side_vertices[0][j];
        grid[j][n] = side_vertices[1][j];
        jo_3d_cut_line(&cut, grid_view[j], grid[j], n);
        if (gouraud)
            jo_3d_subdivision_row_colors(colors[j], table, flat, t, step, n, j);
    }
    // (lit in detail by the point lights: the light of its grid at the points, see jo_3d_light_detail_level())
    if (gouraud && ctx->light_detail != JO_NULL)
        jo_3d_light_detail_points(ctx->light_detail, colors, n);
    // Sort key: the key of the whole polygon for JO_3D_SORT_MIN and JO_3D_SORT_MAX (for instance the ground under a wall)
    jo_3d_set_forced_key(ctx, v, a);
    // (cut for its light only: the key of the polygon drawn as one, see jo_3d_emit_polygon())
    if (ctx->light_whole && ctx->forced_key < 0)
        ctx->forced_key = jo_3d_center_key(v[0]->zc, v[1]->zc, v[2]->zc, v[3]->zc);
    own_keys = ctx->forced_key < 0;
    sort_parts = n;
    if (own_keys && ((v[0]->zc | v[1]->zc | v[2]->zc | v[3]->zc) & (JO_3D_CODE_NEAR | JO_3D_CODE_VIEW | JO_3D_CODE_GUARD)) == 0)
    {
        sort_parts = jo_3d_sort_parts(v, jo_3d_tiles_of(a->texture_id), n);
        if (sort_parts == 0)
            ctx->forced_key = jo_3d_center_key(v[0]->zc, v[1]->zc, v[2]->zc, v[3]->zc);
    }
    s.ctx = ctx;
    s.near_z = near_z;
    s.w = w;
    s.right = right;
    s.bottom = bottom;
    s.p = p;
    s.a = a;
    s.tiles = jo_3d_tiles_of(a->texture_id);
    s.mirrored = mirrored;
    s.triangle = v[3] == v[2];
    // (the usual parts: see jo_3d_emit_part(). The key of the whole polygon set above: JO_3D_SORT_MIN, JO_3D_SORT_MAX)
    s.fast = !ctx->mirror && ctx->front_shift < 0 && a->plane == JO_3D_SINGLE_PLANE && (a->sort & JO_3D_USE_TEXTURE) && !jo_3d_is_lit(a) &&
             (ctx->forced_key >= 0 || (a->sort & JO_3D_SORT_MASK) == JO_3D_SORT_CENTER);
    // Tiles: the back face of a dual plane polygon is mirrored (see jo_3d_emit_polygon()), the flips (horizontal: 0x10,
    // vertical: 0x20, see JO_VDP1_DIRECTION_FLIP_MASK)
    s.flip_x = mirrored != ((a->direction & 0x10) != 0);
    s.flip_y = (a->direction & 0x20) != 0;
    // The tiles of a level are one under the other in a sprite (RGB: 2 bytes per pixel, 16 colors: 2 pixels per byte), their
    // sizes are multiples of 8 bytes (see jo_3d_set_texture_subdivision()): tile k at the address of the sprite + k x the size
    // of a tile / 8 (JO_3D_TILE_FINE_LEVELS levels at most; the parts of n == 2 that cross the near plane are cut again: level 1,
    // and the finer levels for the parts that cross it, see jo_3d_tile_level())
    for (JO_ZERO(k); k < JO_3D_TILE_LEVEL_COUNT(s.tiles); ++k)
    {
        texture = jo_3d_tile_level(s.tiles, k, &th, &i);
        s.tile_step[k] = (unsigned int)JO_DIV_BY_8(th * jo_3d_tile_line_bytes(texture)) << 16;
        s.tile_words[k] = (((unsigned int)texture->adr << 16) | ((unsigned int)JO_DIV_BY_8(texture->width) << 8) | (unsigned int)th) +
                          (unsigned int)i * s.tile_step[k];
    }
    fine = JO_3D_TILE_LEVEL_COUNT(s.tiles) > JO_3D_TILE_LEVELS;
    s.commands = commands;
    s.keys = keys;
    s.reserved = reserved;
    s.used = used;
    s.light = light;
    s.context = context;
    result = true;
#ifdef JO_TEST_SUBDIVISION_COUNT
    k = (int)*used;
#endif
    // The parts to draw first: a part outside of a side of the screen or behind the near plane has nothing to draw (the test of
    // jo_3d_emit_tile(), without its call). In a list (row x 8 + column), from a loop of the codes of the points alone: about
    // half of the parts of the polygons near the camera are out (under the screen, behind the camera), each one cost 130
    // cycles in the loop of the parts drawn (its registers on the stack)
    JO_ZERO(visible);
    for (JO_ZERO(j); j < n; ++j)
    {
        const jo_3d_vertex                  *upper;
        const jo_3d_vertex                  *lower;
        unsigned int                        left_codes;
        unsigned int                        right_codes;

        upper = grid[j];
        lower = grid[j + 1];
        left_codes = (unsigned int)(upper[0].zc & lower[0].zc);
        for (JO_ZERO(i); i < n; ++i)
        {
            right_codes = (unsigned int)(upper[i + 1].zc & lower[i + 1].zc);
            if (!(left_codes & right_codes & (JO_3D_CODE_SCREEN | JO_3D_CODE_NEAR)))
                parts[visible++] = (unsigned char)(JO_MULT_BY_8(j) + i);
            left_codes = right_codes;
        }
    }
    for (JO_ZERO(m); m < visible && result; ++m)
    {
        j = parts[m] >> 3;
        i = parts[m] & 7;
        corners[0] = &grid[j][i];
        corners[1] = &grid[j][i + 1];
        corners[2] = &grid[j + 1][i + 1];
        corners[3] = &grid[j + 1][i];
        // (the positions in the view space are read only by a part that crosses the near plane or goes far outside of
        // the screen, see jo_3d_emit_tile())
        any = (unsigned int)(corners[0]->zc | corners[1]->zc | corners[2]->zc | corners[3]->zc) & JO_3D_CODE_MASK;
        if (own_keys && sort_parts == 2 && n == 4)
        {
            j &= ~1;
            i &= ~1;
            ctx->forced_key = jo_3d_center_key(grid[j][i].zc, grid[j][i + 2].zc, grid[j + 2][i + 2].zc, grid[j + 2][i].zc);
            j = parts[m] >> 3;
            i = parts[m] & 7;
        }
        if (gouraud)
        {
            part_colors[0] = colors[j][i];
            part_colors[1] = colors[j][i + 1];
            part_colors[2] = colors[j + 1][i + 1];
            part_colors[3] = colors[j + 1][i];
        }
        // (most parts: drawn here, no call of the recursive jo_3d_emit_tile(); a part of 2 x 2
        // that the perspective distorts: cut again, see jo_3d_fine_part() (the error of the
        // whole polygon was under the limit of 4 x 4 parts, its parts next to the camera over the limit); the finer tiles:
        // the 4 x 4 parts cut again too; without them, the 4 x 4 parts are the last level: drawn here as one, as they are
        // or in cells, see jo_3d_emit_tile_part(), with the positions of their corners in the view)
        part = JO_3D_PART_UNTESTED;
        // (cut for its light only: the texture of the whole polygon, its parts as they are)
        if (ctx->light_parts)
            part = JO_3D_PART_WHOLE;
        else if (!(any & (JO_3D_CODE_NEAR | JO_3D_CODE_GUARD)))
            part = n == 4 ? jo_3d_fine_part(&s, corners, !fine) :
                   (jo_3d_fine_part(&s, corners, !fine) != JO_3D_PART_WHOLE ?
                    JO_3D_PART_UNTESTED : JO_3D_PART_WHOLE);
        if (part != JO_3D_PART_WHOLE)
            for (JO_ZERO(k); k < 3; ++k)
            {
                corner_view[0][k] = grid_view[j][i][k];
                corner_view[1][k] = grid_view[j][i + 1][k];
                corner_view[2][k] = grid_view[j + 1][i + 1][k];
                corner_view[3][k] = grid_view[j + 1][i][k];
            }
        if (part == JO_3D_PART_WHOLE || (n == 4 && !fine && part != JO_3D_PART_UNTESTED))
        {
            result = jo_3d_emit_tile_part(&s, (const jo_fixed (*)[3])corner_view, corners, gouraud ? part_colors : JO_NULL, n == 4 ? 1 : 0,
                                          i, j, 0, any, part);
            continue;
        }
        result = jo_3d_emit_tile(&s, (const jo_fixed (*)[3])corner_view, corners, gouraud ? part_colors : JO_NULL, n == 4 ? 1 : 0, i, j, 0);
    }
    // The polygon after this one sorted with it (JO_3D_SORT_PREVIOUS: a picture on a wall) is drawn after all its parts: the
    // key of its nearest vertex (the parts are sorted on their centers: all farther. With the key of the last part, the
    // parts nearer than it were drawn over the picture)
    if (own_keys && sort_parts != 0)
        ctx->previous_polygon_z = JO_MAX(*ctx->near_z, JO_MIN(JO_MIN(v[0]->zc, v[1]->zc), JO_MIN(v[2]->zc, v[3]->zc)) & ~JO_3D_CODE_MASK);
    ctx->forced_key = -1;
#ifdef JO_TEST_SUBDIVISION_COUNT
    // Test (not for release): the commands of the parts of each CPU in the frame (the polygons drawn in parts: 1 command
    // each else)
    *(volatile int *)JO_CACHE_THROUGH(&__jo_test_subdivision_commands[ctx->slave ? 1 : 0]) += (int)*used - k - 1;
#endif
    return (result);
}

/** @brief After the parts of a polygon: the polygon sorted after it (JO_3D_SORT_PREVIOUS) is drawn after all of them (see
 *  jo_3d_emit_subdivided_polygon()), the key of the next polygon its own */
static void                                 jo_3d_end_parts(jo_3d_cpu_context * const ctx, jo_3d_vertex * const v[4])
{
    ctx->texture_words = 0;
    if (ctx->forced_key < 0)
        ctx->previous_polygon_z = JO_MAX(*ctx->near_z, JO_MIN(JO_MIN(v[0]->zc, v[1]->zc), JO_MIN(v[2]->zc, v[3]->zc)) & ~JO_3D_CODE_MASK);
    ctx->forced_key = -1;
}

/** @brief The common data of the parts of a polygon drawn in bands or as a grid (the parts near the camera and the big parts
 *  partly out of the screen are drawn as the tiles: see jo_3d_emit_cells() and jo_3d_crop_part())
 */
static void                                 jo_3d_init_parts(jo_3d_subdivision * const s, jo_3d_cpu_context * const ctx, const jo_fixed near_z,
                                                             const jo_vdp1_window * const w, const int right, const int bottom,
                                                             const jo_3d_polygon * const p, const jo_3d_polygon_attribute * const a,
                                                             jo_vdp1_command * const commands, unsigned short * const keys,
                                                             const unsigned int reserved, unsigned int * const used,
                                                             jo_3d_light_context * const light, jo_3d_clip_context * const context)
{
    s->ctx = ctx;
    s->near_z = near_z;
    s->w = w;
    s->right = right;
    s->bottom = bottom;
    s->p = p;
    s->a = a;
    s->tiles = JO_NULL;
    s->mirrored = false;
    s->triangle = false;
    s->flip_x = (a->direction & 0x10) != 0;
    s->flip_y = (a->direction & 0x20) != 0;
    s->fast = false;
    s->commands = commands;
    s->keys = keys;
    s->reserved = reserved;
    s->used = used;
    s->light = light;
    s->context = context;
}

/** @brief Draw a part of a polygon drawn in bands or as a grid: between 2 rows of points (top: its corners A and B, bottom:
 *  D and C), its lines of a texture (the tile tile of th lines of the sprite texture). Through the near plane or far outside
 *  of the screen: in cells (jo_3d_emit_cells()); big and partly out of the screen: cut
 *  along its lines where it leaves the screen (jo_3d_crop_part())
 *  @param top_view View space positions of the top row (2 points from the part)
 *  @param words Texture words of the command (0: the texture of the polygon, its smaller copies far away)
 *  @param borders Its edges on the edges of the polygon, grown by 1 pixel (see jo_3d_grow_borders()), 0: none
 *  @return false if the command table is full
 */
static bool                                 jo_3d_emit_part_of(jo_3d_subdivision * const s, jo_3d_vertex * const top, jo_3d_vertex * const bottom,
                                                               const jo_fixed (* const top_view)[3], const jo_fixed (* const bottom_view)[3],
                                                               const unsigned short * const colors, const jo_texture_definition * const texture,
                                                               const int tile, const int th, const unsigned int words, const unsigned int borders)
{
    jo_fixed                                view[4][3];
    jo_3d_vertex                            grown[4];
    jo_3d_vertex                            *corners[4];
    unsigned int                            any;
    bool                                    result;
    int                                     k;

    corners[0] = &top[0];
    corners[1] = &top[1];
    corners[2] = &bottom[1];
    corners[3] = &bottom[0];
    // (out of a side of the screen or behind the near plane: nothing to draw)
    if ((corners[0]->zc & corners[1]->zc & corners[2]->zc & corners[3]->zc) & (JO_3D_CODE_SCREEN | JO_3D_CODE_NEAR))
        return (true);
    any = (unsigned int)(corners[0]->zc | corners[1]->zc | corners[2]->zc | corners[3]->zc) & JO_3D_CODE_MASK;
    if (any & (JO_3D_CODE_NEAR | JO_3D_CODE_VIEW | JO_3D_CODE_GUARD))
    {
        for (JO_ZERO(k); k < 3; ++k)
        {
            view[0][k] = top_view[0][k];
            view[1][k] = top_view[1][k];
            view[2][k] = bottom_view[1][k];
            view[3][k] = bottom_view[0][k];
        }
        k = jo_3d_emit_cells(s, (const jo_fixed (*)[3])view, corners, colors, texture, tile * th, th,
                             !jo_3d_reads_frame_buffer(s->a->draw_mode));
        if (k >= 0)
            return (k != 0);
        s->ctx->texture_words = words;
        result = jo_3d_emit_clipped_polygon(s->ctx, corners, (const jo_fixed (*)[3])view, any, s->near_z, s->w, s->right, s->bottom, s->p,
                                            s->a, colors, s->commands, s->keys, s->reserved, s->used, s->light, s->context);
        s->ctx->texture_words = 0;
        return (result);
    }
    if ((any & JO_3D_CODE_SCREEN) && jo_3d_part_is_big(corners))
    {
        if (jo_3d_crop_part(s, corners, colors, texture, tile * th, th, borders, &result))
            return (result);
    }
    s->ctx->texture_words = words;
    if (borders != 0)
    {
        jo_3d_grow_borders(corners, grown, borders);
        result = jo_3d_emit_polygon_call(s->ctx, &grown[0], &grown[1], &grown[2], &grown[3], colors, s->p, s->a, s->commands, s->keys,
                                         s->reserved, s->used, s->light);
    }
    else
        result = jo_3d_emit_polygon_call(s->ctx, corners[0], corners[1], corners[2], corners[3], colors, s->p, s->a, s->commands, s->keys,
                                         s->reserved, s->used, s->light);
    s->ctx->texture_words = 0;
    return (result);
}

/** @brief Most distance of a point of a grid from the center of the screen (pixels, see __jo_3d_grid_project_loop()): the
 *  coordinates of the VDP1 stay in its range */
# define JO_3D_CLAMPED_CELL_LIMIT           (2000)

/** @brief Cells along a side of a polygon drawn as a grid: its longest edge on that side (view space) divided by the size of
 *  a cell, rounded (1 to JO_3D_GRID_MAX)
 */
static int                                  jo_3d_grid_cells(const jo_fixed a[3], const jo_fixed b[3], const jo_fixed c[3], const jo_fixed d[3],
                                                             const int cell)
{
    jo_vector_fixed                         e;
    jo_fixed                                length;
    jo_fixed                                other;

    e.x = b[0] - a[0];
    e.y = b[1] - a[1];
    e.z = b[2] - a[2];
    length = jo_vector_fixed_length(&e);
    e.x = d[0] - c[0];
    e.y = d[1] - c[1];
    e.z = d[2] - c[2];
    other = jo_vector_fixed_length(&e);
    length = JO_MAX(length, other);
    return (JO_MAX(1, JO_MIN(JO_3D_GRID_MAX, jo_fixed2int(length + JO_MULT_BY_65536(JO_DIV_BY_2(cell))) / cell)));
}

/** @brief Check if the cells of a grid must go through jo_3d_emit_part() (the fog of their corners, see jo_3d_emit_grid()) */
static  __jo_force_inline bool              jo_3d_lean_cells_off(const jo_3d_cpu_context * const ctx)
{
#ifdef JO_COMPILE_WITH_3D_FOG_SUPPORT
    if (ctx->fog->enabled)
        return (true);
#else
    JO_UNUSED_ARG(ctx);
#endif
    return (false);
}

/** @brief Most points of a row of a strip of a grid cut in parts (see jo_3d_emit_grid(): 2 parts a cell, JO_3D_GRID_MAX cells) */
# define JO_3D_GRID_ROW_MAX                 (2 * JO_3D_GRID_MAX + 1)

/** @brief Parameters of __jo_3d_grid_project_loop() (the offsets are used by the assembly) */
typedef struct
{
    jo_fixed                                pd_high;    // 0: projection distance << 16, as a 64 bits dividend
    jo_fixed                                pd_low;     // 4
    jo_fixed                                clamp_z;    // 8: a point nearer than this is projected at this depth
    jo_fixed                                near_z;     // 12
    int                                     cx;         // 16
    int                                     cy;         // 20
    int                                     right;      // 24
    int                                     bottom;     // 28
    int                                     far_right;  // 32: cx + JO_3D_CLAMPED_CELL_LIMIT
    int                                     far_left;   // 36: cx - JO_3D_CLAMPED_CELL_LIMIT
    int                                     far_bottom; // 40: cy + JO_3D_CLAMPED_CELL_LIMIT
    int                                     far_top;    // 44: cy - JO_3D_CLAMPED_CELL_LIMIT
    int                                     view_step;  // 48: bytes from a point to the next (input)
    int                                     out_step;   // 52: (output)
}                                           jo_3d_grid_projection;

/** @brief What the lean cells of a polygon drawn as a grid read (see jo_3d_grid_lean_cells(): near each other, a few
 *  registers) */
typedef struct
{
    unsigned int                            words[4];       // Texture words of the cells of a run: the cell i has words[i & 3]
    unsigned int                            ctrl;           // The words of their commands (see jo_3d_emit_polygon())
    unsigned int                            mode_inside;    // The second one: all its corners on the screen
    unsigned int                            mode_clipped;   // Some out of it (behind the near plane, the VDP1 pre-clips it)
    unsigned int                            grda;
    jo_fixed                                near_key;       // The smallest key, the key of all of them (see key_mask)
    jo_fixed                                key_mask;       // 0: the key of the polygon for all its cells (near_key)
    int                                     depth_bias;
    jo_3d_command_word                      *command;       // The next command written
    unsigned short                          *key;           // Its key
    unsigned short                          *keys_end;
    jo_fixed                                last_key;
    jo_3d_cpu_context                       *ctx;
}                                           jo_3d_grid_lean;

/** @brief Common data of the cells of a polygon drawn as a grid (see jo_3d_emit_grid()) */
typedef struct
{
    jo_3d_subdivision                       s;          // The cells drawn by the general functions (see jo_3d_emit_part_of())
    const jo_texture_definition             *texture;
    const jo_3d_texture_tiles               *tiles;
    unsigned int                            tile_base[2];   // Texture words of the first tile of the 2 x 2 and 4 x 4 tiles
    unsigned int                            tile_step[2];   // From a tile to the next
    jo_3d_grid_lean                         l;          // The lean cells (see jo_3d_grid_run())
    jo_3d_grid_projection                   projection; // See __jo_3d_grid_project_loop()
    bool                                    lean;       // The cells written by jo_3d_grid_run()
    bool                                    fast;       // Else by jo_3d_emit_part()
    bool                                    mirrored;   // The back of a polygon of 2 planes: its cells B, A, D, C
    bool                                    grow;       // The edges of the polygon 1 pixel bigger (see jo_3d_grow_borders())
    bool                                    shaded;     // Gouraud colors at each point (else the table of the polygon)
}                                           jo_3d_grid;

/** @brief Project a row of points of a grid (view space, assembly below): the division of the next point computed while a
 *  point is projected; a point nearer than the camera (or behind it) projected at a small depth (jo_3d_grid_projection.clamp_z:
 *  the cells are small, the part of the texture squeezed is out of the screen), far away from the screen at
 *  JO_3D_CLAMPED_CELL_LIMIT pixels at most (JO_3D_CODE_GUARD in front of the near plane: the cell is clipped, see
 *  jo_3d_emit_grid(); behind it, the point stays at the limit); the outcodes: the sides of the screen, JO_3D_CODE_NEAR behind
 *  the near plane
 *  @param count Points (1 or more, jo_3d_grid_projection.view_step and out_step from a point to the next)
 */
extern void                                 __jo_3d_grid_project_loop(const jo_fixed (* const view)[3], const int count, jo_3d_vertex * const out,
                                                                      const jo_3d_grid_projection * const k);

#ifdef JO_PC
# define JO_PC_3D_GRID
# include "pc/pc_3d_loops.h"
# undef JO_PC_3D_GRID
#else
/* r4: view space points, r5: count, r6: output, r7: parameters; r13: the quotient of the point (its division started while
   the point before was finished), then its outcode (JO_3D_CODE_LEFT 1, RIGHT 2, TOP 4, BOTTOM 8, GUARD 16, NEAR 32); r1, r2:
   its view space x and y, then its screen position; r10, r11: its depth (and clamped); r8, r9, r3, r14: x, y and depth (and
   clamped) of the next point; r12: division unit */
__asm__(
"    .text\n"
"    .align 2\n"
"    .global ___jo_3d_grid_project_loop\n"
"___jo_3d_grid_project_loop:\n"
"    mov.l r8, @-r15\n"
"    mov.l r9, @-r15\n"
"    mov.l r10, @-r15\n"
"    mov.l r11, @-r15\n"
"    mov.l r12, @-r15\n"
"    mov.l r13, @-r15\n"
"    mov.l r14, @-r15\n"
"    mov.l 99f, r12\n"
"    mov.l @(48, r7), r0\n"              /* view_step */
"    mov.l @r4, r8\n"
"    mov.l @(4, r4), r9\n"
"    mov.l @(8, r4), r3\n"
"    add r0, r4\n"
"    mov.l @(8, r7), r14\n"              /* clamp_z */
"    cmp/ge r14, r3\n"
"    bf 1f\n"
"    mov r3, r14\n"
"1:  mov.l @r7, r0\n"
"    mov.l r14, @r12\n"                  /* DVSR */
"    mov.l r0, @(16, r12)\n"             /* DVDNTH */
"    mov.l @(4, r7), r0\n"
"    mov.l r0, @(20, r12)\n"             /* DVDNTL: starts the division */
"2:  mov.l @(20, r12), r13\n"            /* the quotient (the CPU waits for the end of the division) */
"    mov r8, r1\n"
"    mov r9, r2\n"
"    mov r3, r10\n"
"    dt r5\n"
"    bt.s 3f\n"
"    mov r14, r11\n"
     /* the next point: its division while this one is finished */
"    mov.l @(48, r7), r0\n"
"    mov.l @r4, r8\n"
"    mov.l @(4, r4), r9\n"
"    mov.l @(8, r4), r3\n"
"    add r0, r4\n"
"    mov.l @(8, r7), r14\n"
"    cmp/ge r14, r3\n"
"    bf 4f\n"
"    mov r3, r14\n"
"4:  mov.l @r7, r0\n"
"    mov.l r14, @r12\n"
"    mov.l r0, @(16, r12)\n"
"    mov.l @(4, r7), r0\n"
"    mov.l r0, @(20, r12)\n"
"3:  dmuls.l r1, r13\n"
"    mov.l @(16, r7), r0\n"              /* cx */
"    sts mach, r1\n"
"    dmuls.l r2, r13\n"
"    add r0, r1\n"
"    mov.l @(20, r7), r0\n"              /* cy */
"    mov #0, r13\n"
"    sts mach, r2\n"
"    add r0, r2\n"
"    mov.l @(24, r7), r0\n"              /* outside horizontally (x < 0 or x > right): LEFT 1 or RIGHT 2 */
"    cmp/hi r0, r1\n"
"    bf 5f\n"
"    cmp/pz r1\n"
"    movt r13\n"
"    add #1, r13\n"
"5:  mov.l @(28, r7), r0\n"              /* vertically: TOP 4 or BOTTOM 8 */
"    cmp/hi r0, r2\n"
"    bf 6f\n"
"    cmp/pz r2\n"
"    movt r0\n"
"    add #1, r0\n"
"    shll2 r0\n"
"    or r0, r13\n"
"6:  tst r13, r13\n"                     /* outside: maybe very far */
"    bf 20f\n"
"7:  mov.l @(12, r7), r0\n"              /* behind the near plane: NEAR */
"    cmp/gt r0, r10\n"
"    bt 8f\n"
"    mov #32, r0\n"
"    or r0, r13\n"
"8:  shll16 r1\n"                        /* the packed vertex */
"    extu.w r2, r2\n"
"    or r2, r1\n"
"    mov #-128, r0\n"
"    and r0, r11\n"
"    mov.l r1, @r6\n"
"    or r13, r11\n"
"    mov.l @(52, r7), r0\n"              /* out_step */
"    mov.l r11, @(4, r6)\n"
"    tst r5, r5\n"
"    bf.s 2b\n"
"    add r0, r6\n"
"    mov.l @r15+, r14\n"
"    mov.l @r15+, r13\n"
"    mov.l @r15+, r12\n"
"    mov.l @r15+, r11\n"
"    mov.l @r15+, r10\n"
"    mov.l @r15+, r9\n"
"    rts\n"
"    mov.l @r15+, r8\n"
     /* very far from the screen (more than JO_3D_CLAMPED_CELL_LIMIT from its center): at the limit; in front of the near
        plane, GUARD */
"20: mov.l @(32, r7), r0\n"
"    cmp/gt r0, r1\n"
"    bt 21f\n"
"    mov.l @(36, r7), r0\n"
"    cmp/gt r1, r0\n"
"    bt 21f\n"
"    mov.l @(40, r7), r0\n"
"    cmp/gt r0, r2\n"
"    bt 21f\n"
"    mov.l @(44, r7), r0\n"
"    cmp/gt r2, r0\n"
"    bf 7b\n"
"21: mov.l @(32, r7), r0\n"
"    cmp/gt r0, r1\n"
"    bf 22f\n"
"    mov r0, r1\n"
"22: mov.l @(36, r7), r0\n"
"    cmp/gt r1, r0\n"
"    bf 23f\n"
"    mov r0, r1\n"
"23: mov.l @(40, r7), r0\n"
"    cmp/gt r0, r2\n"
"    bf 24f\n"
"    mov r0, r2\n"
"24: mov.l @(44, r7), r0\n"
"    cmp/gt r2, r0\n"
"    bf 25f\n"
"    mov r0, r2\n"
"25: mov.l @(12, r7), r0\n"
"    cmp/gt r0, r10\n"
"    bf 7b\n"
"    mov #16, r0\n"
"    bra 7b\n"
"    or r0, r13\n"
"    .align 2\n"
"99: .long 0xFFFFFF00\n"
);
#endif

/** @brief Draw a cell of a grid (or a part of a cell) that is not lean (see jo_3d_grid_run() for the others): by
 *  jo_3d_emit_part() or jo_3d_emit_polygon_call()
 *  @param q The corners A, B, C, D (projected)
 *  @param words Texture words (the texture, its smaller copy or a tile)
 *  @param colors Gouraud colors of the corners (jo_3d_grid.shaded), JO_NULL: the table of the polygon
 *  @param borders Its edges on the edges of the polygon (or of the strip, see jo_3d_emit_grid()), grown by 1 pixel
 *  @return false if the command table is full
 */
static bool                                 jo_3d_grid_cell(jo_3d_grid * const g, jo_3d_vertex *q0, jo_3d_vertex *q1, jo_3d_vertex *q2,
                                                            jo_3d_vertex *q3, const unsigned int words, const unsigned short * const colors,
                                                            const unsigned int borders)
{
    jo_3d_cpu_context                       *ctx;
    jo_3d_vertex                            grown[4];
    jo_3d_vertex                            *quad[4];
    unsigned short                          swapped[4];
    bool                                    result;

    // (out of a side of the screen or behind the near plane)
    if ((q0->zc & q1->zc & q2->zc & q3->zc) & (JO_3D_CODE_SCREEN | JO_3D_CODE_NEAR))
        return (true);
    ctx = g->s.ctx;
    if (borders != 0 && g->grow)
    {
        quad[0] = q0;
        quad[1] = q1;
        quad[2] = q2;
        quad[3] = q3;
        jo_3d_grow_borders(quad, grown, borders);
        q0 = &grown[0];
        q1 = &grown[1];
        q2 = &grown[2];
        q3 = &grown[3];
    }
    ctx->texture_words = words;
    if (g->fast)
    {
        if (g->mirrored)
        {
            if (colors != JO_NULL)
            {
                swapped[0] = colors[1];
                swapped[1] = colors[0];
                swapped[2] = colors[3];
                swapped[3] = colors[2];
            }
            result = jo_3d_emit_part(&g->s, q1, q0, q3, q2, colors != JO_NULL ? swapped : JO_NULL);
        }
        else
            result = jo_3d_emit_part(&g->s, q0, q1, q2, q3, colors);
    }
    else
        result = jo_3d_emit_polygon_call(ctx, q0, q1, q2, q3, colors, g->s.p, g->s.a, g->s.commands, g->s.keys, g->s.reserved, g->s.used,
                                         g->s.light);
    ctx->texture_words = 0;
    return (result);
}

/** @brief Parts on a side of the cells of a strip of a grid (1, 2 or 4): through the near plane or very far out of the
 *  screen, 4 (with 2, the cells near the camera were distorted: a corner of a room seen from 30 units, 20 % of the pixels
 *  out of the tolerance of the test); spread in depth, from the distortion of its biggest cell (see
 *  jo_3d_subdivision_level_unbudgeted()); as many as the tiles of the texture and the rows of points allow
 *  @param top The points of the row above the strip
 *  @param bottom The points of the row under it
 *  @param n Cells
 *  @param any The outcodes of its points (or)
 */
static int                                  jo_3d_grid_strip_parts(const jo_3d_grid * const g, const jo_3d_vertex * const top,
                                                                   const jo_3d_vertex * const bottom, const int n, const unsigned int any,
                                                                   const jo_fixed zmin, const jo_fixed zmax)
{
    int                                     levels;
    int                                     size;
    int                                     limit;
    int                                     error;
    int                                     parts;
    int                                     k;
    int                                     i;

    levels = JO_3D_TILE_LEVEL_COUNT(g->tiles);
    if (levels == 0)
        return (1);
    // (through the near plane, or very far out of the screen: its cells cut, the parts out of the screen skipped, the parts
    // through the near plane clipped)
    if (any & (JO_3D_CODE_NEAR | JO_3D_CODE_GUARD))
        parts = 4;
    else
    {
        // (the depths of the strip spread: the biggest cell on the screen, its distortion; see
        // jo_3d_subdivision_level_unbudgeted())
        if (zmax - zmin < JO_DIV_BY_8(zmin))
            return (1);
        // (the cells of a row grow or shrink from one end to the other: its first, middle and last cells)
        JO_ZERO(size);
        for (JO_ZERO(k); k < 3; ++k)
        {
            i = k == 0 ? 0 : (k == 1 ? JO_DIV_BY_2(n) : n - 1);
            size = JO_MAX(size, JO_ABS(JO_3D_VERTEX_X(&top[i + 1]) - JO_3D_VERTEX_X(&top[i])));
            size = JO_MAX(size, JO_ABS(JO_3D_VERTEX_X(&bottom[i + 1]) - JO_3D_VERTEX_X(&bottom[i])));
            size = JO_MAX(size, JO_ABS(JO_3D_VERTEX_Y(&bottom[i]) - JO_3D_VERTEX_Y(&top[i])));
        }
        limit = JO_DIV_BY_2(jo_3d_cut_limit(g->tiles) + 1);
        if (size < JO_MULT_BY_4(limit))
            return (1);
        error = jo_3d_slide_error(size, zmin, zmax);
        if (error <= limit)
            return (1);
        parts = error > JO_MULT_BY_2(limit) ? 4 : 2;
    }
    if (parts == 4 && (levels < 2 || 4 * n + 1 > JO_3D_GRID_ROW_MAX))
        parts = 2;
    if (2 * n + 1 > JO_3D_GRID_ROW_MAX)
        parts = 1;
    return (parts);
}

/** @brief The move 1 pixel out of the edge of a run of cells from a point to the next one (see jo_3d_grow_edge(): the
 *  normal of the edge, toward the outside, along its main axis)
 *  @param outside 1 if the normal (Y, -X) of the edges in the order A, B, C, D points out of the run, else -1
 *  @param move Output: the move along X and Y (one of them 0)
 */
static  __jo_force_inline void              jo_3d_grid_edge_move(const jo_3d_vertex * const from, const jo_3d_vertex * const to,
                                                                 const int outside, int move[2])
{
    int                                     ex;
    int                                     ey;

    ex = (JO_3D_VERTEX_Y(to) - JO_3D_VERTEX_Y(from)) * outside;
    ey = (JO_3D_VERTEX_X(from) - JO_3D_VERTEX_X(to)) * outside;
    JO_ZERO(move[0]);
    JO_ZERO(move[1]);
    if (ex == 0 && ey == 0)
        return;
    if (JO_ABS(ex) >= JO_ABS(ey))
        move[0] = ex > 0 ? 1 : -1;
    else
        move[1] = ey > 0 ? 1 : -1;
}

/** @brief Move a point of a run of cells by the moves of 2 edges, in the order of jo_3d_grow_borders() (the second one
 *  replaces the first one along its axis): its packed position changed (the carry of Y kept out of X)
 */
static  __jo_force_inline void              jo_3d_grid_move_point(jo_3d_vertex * const v, const int first[2], const int second[2])
{
    unsigned int                            xy;

    xy = (unsigned int)v->xy;
    v->xy = (int)(((xy & 0xFFFF0000u) + ((unsigned int)(second[0] != 0 ? second[0] : first[0]) << 16)) |
                  ((xy + (unsigned int)(second[1] != 0 ? second[1] : first[1])) & 0xFFFFu));
}

/** @brief Check if a cell of a run is big on the screen (see jo_3d_part_is_big(): not inlined, only the cells partly out of
 *  the screen) */
static __attribute__((noinline)) bool       jo_3d_grid_big(const jo_3d_vertex * const top, const jo_3d_vertex * const bottom)
{
    jo_3d_vertex                            *q[4];

    q[0] = (jo_3d_vertex *)&top[0];
    q[1] = (jo_3d_vertex *)&top[1];
    q[2] = (jo_3d_vertex *)&bottom[1];
    q[3] = (jo_3d_vertex *)&bottom[0];
    return (jo_3d_part_is_big(q));
}

#ifdef JO_COMPILE_WITH_PROFILER_SUPPORT
/** @brief Count the pixels of a cell for the profiler (see jo_3d_emit_polygon()) */
static __attribute__((noinline)) void       jo_3d_grid_count_pixels(jo_3d_cpu_context * const ctx, const jo_vdp1_command * const c)
{
    ctx->pixels += (JO_MAX(JO_MAX(JO_MAX(JO_ABS(c->xd - c->xa), JO_ABS(c->yd - c->ya)), JO_MAX(JO_ABS(c->xc - c->xb), JO_ABS(c->yc - c->yb))),
                           (int)(c->size & 0xFF)) + 1) *
                   (JO_MAX(JO_MAX(JO_MAX(JO_ABS(c->xb - c->xa), JO_ABS(c->yb - c->ya)), JO_MAX(JO_ABS(c->xc - c->xd), JO_ABS(c->yc - c->yd))),
                           (int)JO_MULT_BY_8((c->size >> 8) & 0x3F)) + 1);
}
#endif

/** @brief The 4 edges of a cell (see jo_3d_grow_borders()): a cell of a lean grid clipped by jo_3d_emit_part_of() has lean
 *  cells on its sides that are not moved, it covers the cracks between them (a pixel of the background was seen) */
# define JO_3D_GRID_ALL_EDGES               (15u)

/** @brief Most cells of a run of cells (see jo_3d_grid_run()) */
# define JO_3D_GRID_RUN_MAX                 (JO_3D_GRID_ROW_MAX - 1)

/** @brief The loop of jo_3d_grid_lean_cells() (mirrored: a constant, one loop for each case) */
static  __jo_force_inline int               jo_3d_grid_lean_loop(jo_3d_grid_lean * const l, const jo_3d_vertex *top, const jo_3d_vertex *bottom,
                                                                 const int first, const int count, const bool crop, unsigned char * const special,
                                                                 const bool mirrored)
{
    jo_3d_command_word                      *cw;
    unsigned short                          *key;
    unsigned int                            any;
    int                                     sort_key;
    int                                     n;
    int                                     i;
    jo_fixed                                k;
    jo_fixed                                z0;
    jo_fixed                                z1;
    jo_fixed                                z2;
    jo_fixed                                z3;

    cw = l->command;
    key = l->key;
    JO_ZERO(n);
    for (JO_ZERO(i); i < count; ++i, ++top, ++bottom)
    {
        z0 = top[0].zc;
        z1 = top[1].zc;
        z2 = bottom[1].zc;
        z3 = bottom[0].zc;
        if ((z0 & z1 & z2 & z3) & (JO_3D_CODE_SCREEN | JO_3D_CODE_NEAR))
            continue;
        any = (unsigned int)(z0 | z1 | z2 | z3) & JO_3D_CODE_MASK;
        // (through the near plane or very far out of the screen; with crop, partly out of it and big)
        if ((any & (JO_3D_CODE_NEAR | JO_3D_CODE_GUARD)) || (crop && (any & JO_3D_CODE_SCREEN) && jo_3d_grid_big(top, bottom)))
        {
            special[n++] = (unsigned char)i;
            continue;
        }
        if (key == l->keys_end)
        {
            n = -1;
            break;
        }
        k = (JO_DIV_BY_4(z0) + JO_DIV_BY_4(z1) + JO_DIV_BY_4(z2) + JO_DIV_BY_4(z3)) & l->key_mask;
        if (k < l->near_key)
            k = l->near_key;
        l->last_key = k;
        sort_key = JO_FIXED_TO_INT(k) + l->depth_bias;
        *key++ = sort_key < 0 ? 0 : (sort_key > JO_VDP1_MAX_KEY ? JO_VDP1_MAX_KEY : (unsigned short)sort_key);
        cw[0] = l->ctrl;
        cw[1] = any == 0 ? l->mode_inside : l->mode_clipped;
        cw[2] = l->words[(first + i) & 3];
        // (the back of a polygon of 2 planes: B, A, D, C as jo_3d_emit_polygon())
        if (mirrored)
        {
            cw[3] = (unsigned int)top[1].xy;
            cw[4] = (unsigned int)top[0].xy;
            cw[5] = (unsigned int)bottom[0].xy;
            cw[6] = (unsigned int)bottom[1].xy;
        }
        else
        {
            cw[3] = (unsigned int)top[0].xy;
            cw[4] = (unsigned int)top[1].xy;
            cw[5] = (unsigned int)bottom[1].xy;
            cw[6] = (unsigned int)bottom[0].xy;
        }
#ifdef JO_PC
        cw[7] = l->grda | (mirrored ? __jo_pc_polygon(&top[1], &top[0], &bottom[0], &bottom[1]) :
                                      __jo_pc_polygon(&top[0], &top[1], &bottom[1], &bottom[0]));
#else
        cw[7] = l->grda;
#endif
#ifdef JO_COMPILE_WITH_PROFILER_SUPPORT
        if (__jo_profile_pixels)
            jo_3d_grid_count_pixels(l->ctx, (const jo_vdp1_command *)cw);
#endif
        cw += sizeof(jo_vdp1_command) / sizeof(jo_3d_command_word);
    }
    l->command = cw;
    l->key = key;
    return (n);
}

/** @brief Write the commands of the lean cells between 2 rows of points (see jo_3d_grid_cell(): the same commands, the words
 *  of the polygon read from jo_3d_grid_lean)
 *  @param first The index of the first cell in its run (its texture words, see jo_3d_grid_lean)
 *  @param crop The cells partly out of the screen and big (see jo_3d_part_is_big()) left to the caller (and the cells very
 *         far out of the screen)
 *  @param special Output: these cells (their index)
 *  @return Their count, -1 if the command table is full
 */
static __attribute__((noinline)) int        jo_3d_grid_lean_cells(jo_3d_grid_lean * const l, const jo_3d_vertex * const top,
                                                                  const jo_3d_vertex * const bottom, const int first, const int count,
                                                                  const bool crop, unsigned char * const special)
{
    return (jo_3d_grid_lean_loop(l, top, bottom, first, count, crop, special, false));
}

/** @brief jo_3d_grid_lean_cells() for the back of a polygon of 2 planes */
static __attribute__((noinline)) int        jo_3d_grid_lean_cells_mirrored(jo_3d_grid_lean * const l, const jo_3d_vertex * const top,
                                                                           const jo_3d_vertex * const bottom, const int first,
                                                                           const int count, const bool crop, unsigned char * const special)
{
    return (jo_3d_grid_lean_loop(l, top, bottom, first, count, crop, special, true));
}

/** @brief Write the lean cells of a run of cells (about 4 times faster than jo_3d_grid_cell(), the same commands): the cells
 *  between 2 rows of points of a grid; the points on the edges of the polygon (or of the strip) moved 1 pixel out while the
 *  run is written (see jo_3d_grow_borders())
 *  @param top The points of the row above
 *  @param bottom The points of the row under
 *  @param count Cells
 *  @param edges The edges of the run on the edges of the polygon or of the strip: 1 above, 4 under (the first and the last
 *         cells are always on its sides)
 *  @param crop The cells partly out of the screen and big (see jo_3d_part_is_big()) left to the caller
 *  @param special Output: the cells left to the caller (very far out of the screen, big, or all of them if they are not lean)
 *  @param special_count Output: their count
 *  @return false if the command table is full
 */
static bool                                 jo_3d_grid_run(jo_3d_grid * const g, jo_3d_vertex * const top, jo_3d_vertex * const bottom,
                                                           const int count, const unsigned int edges, const bool crop, unsigned char * const special,
                                                           int * const special_count)
{
    jo_3d_cpu_context                       *ctx;
    int                                     (*cells)(jo_3d_grid_lean * const, const jo_3d_vertex * const, const jo_3d_vertex * const, const int,
                                                     const int, const bool, unsigned char * const);
    unsigned int                            saved_top[JO_3D_GRID_RUN_MAX + 1];
    unsigned int                            saved_bottom[JO_3D_GRID_RUN_MAX + 1];
    unsigned short                          *first_key;
    int                                     moves[4][2];
    int                                     none[2];
    int                                     outside;
    int                                     n;
    int                                     i;

    if (!g->lean)
    {
        for (JO_ZERO(i); i < count; ++i)
            special[i] = (unsigned char)i;
        *special_count = count;
        return (true);
    }
    if (g->grow)
    {
        // (the side of the outside: the sign of the area of the run, its diagonals crossed)
        outside = (JO_3D_VERTEX_X(&bottom[count]) - JO_3D_VERTEX_X(&top[0])) * (JO_3D_VERTEX_Y(&bottom[0]) - JO_3D_VERTEX_Y(&top[count])) -
                  (JO_3D_VERTEX_X(&bottom[0]) - JO_3D_VERTEX_X(&top[count])) * (JO_3D_VERTEX_Y(&bottom[count]) - JO_3D_VERTEX_Y(&top[0])) >= 0 ? 1 : -1;
        JO_ZERO(moves[0][0]);
        JO_ZERO(moves[0][1]);
        JO_ZERO(moves[2][0]);
        JO_ZERO(moves[2][1]);
        JO_ZERO(none[0]);
        JO_ZERO(none[1]);
        jo_3d_grid_edge_move(&top[count], &bottom[count], outside, moves[1]);
        jo_3d_grid_edge_move(&bottom[0], &top[0], outside, moves[3]);
        saved_top[0] = (unsigned int)top[0].xy;
        saved_top[count] = (unsigned int)top[count].xy;
        saved_bottom[0] = (unsigned int)bottom[0].xy;
        saved_bottom[count] = (unsigned int)bottom[count].xy;
        if (edges & 1u)
        {
            jo_3d_grid_edge_move(&top[0], &top[count], outside, moves[0]);
            for (i = 1; i < count; ++i)
            {
                saved_top[i] = (unsigned int)top[i].xy;
                jo_3d_grid_move_point(&top[i], moves[0], none);
            }
        }
        if (edges & 4u)
        {
            jo_3d_grid_edge_move(&bottom[count], &bottom[0], outside, moves[2]);
            for (i = 1; i < count; ++i)
            {
                saved_bottom[i] = (unsigned int)bottom[i].xy;
                jo_3d_grid_move_point(&bottom[i], moves[2], none);
            }
        }
        jo_3d_grid_move_point(&top[0], moves[0], moves[3]);
        jo_3d_grid_move_point(&top[count], moves[0], moves[1]);
        jo_3d_grid_move_point(&bottom[count], moves[1], moves[2]);
        jo_3d_grid_move_point(&bottom[0], moves[2], moves[3]);
    }
    ctx = g->s.ctx;
    first_key = &g->s.keys[*g->s.used];
    g->l.command = (jo_3d_command_word *)&g->s.commands[*g->s.used];
    g->l.key = first_key;
    cells = g->mirrored ? jo_3d_grid_lean_cells_mirrored : jo_3d_grid_lean_cells;
    n = cells(&g->l, top, bottom, 0, count, crop, special);
    if (g->l.key != first_key)
    {
        ctx->previous_polygon_z = g->l.last_key;
        *ctx->displayed_polygon_count = (unsigned short)(*ctx->displayed_polygon_count + (g->l.key - first_key));
        *g->s.used += (unsigned int)(g->l.key - first_key);
    }
    if (g->grow)
    {
        for (i = (edges & 1u) ? 0 : count; i <= count; i += (edges & 1u) ? 1 : count)
            top[i].xy = (int)saved_top[i];
        for (i = (edges & 4u) ? 0 : count; i <= count; i += (edges & 4u) ? 1 : count)
            bottom[i].xy = (int)saved_bottom[i];
        top[0].xy = (int)saved_top[0];
        bottom[0].xy = (int)saved_bottom[0];
    }
    *special_count = n < 0 ? 0 : n;
    return (n >= 0);
}

// ceil(2^28 / n). For i <= 4n, rounding adds less than 64/4096 of a fixed point unit
// after scaling, below the smallest nonzero gap to an integer (1/64). Exact even at the last point.
#define JO_GRID_RECIP(N) (((1u << 28) + (N) - 1) / (N))
static const unsigned int jo_3d_grid_inverse[] = {
    0, JO_GRID_RECIP(1), JO_GRID_RECIP(2), JO_GRID_RECIP(3), JO_GRID_RECIP(4),
    JO_GRID_RECIP(5), JO_GRID_RECIP(6), JO_GRID_RECIP(7), JO_GRID_RECIP(8),
    JO_GRID_RECIP(9), JO_GRID_RECIP(10), JO_GRID_RECIP(11), JO_GRID_RECIP(12),
    JO_GRID_RECIP(13), JO_GRID_RECIP(14), JO_GRID_RECIP(15), JO_GRID_RECIP(16)
};
#undef JO_GRID_RECIP
_Static_assert(JO_3D_GRID_MAX <= 16 && JO_3D_BANDS_MAX <= 16, "extend the grid reciprocals");

/** @brief Draw a polygon of a texture that repeats (see jo_3d_set_texture_grid()) as a grid of cells, the whole texture on
 *  each one: the VDP1 maps a texture without perspective, on cells of a few pixels to a few dozen it doesn't fan out. Only
 *  the 4 corners come from the transformation: the points of the grid are placed in the view space between them (a step
 *  added from a point to the next), row by row (2 rows kept), projected (see __jo_3d_grid_project_loop()), the corners kept as
 *  they were projected (the same as the polygons next to it). The grid is drawn strip by strip (the cells between 2 rows): out
 *  of the screen or behind the camera, skipped; through the near plane or spread in depth, its cells in 2 x 2 or 4 x 4 parts
 *  with the tiles of the texture (jo_3d_set_texture_grid() makes them), the rows of parts shared with the strip above; the
 *  lean cells written in the command table a row at a time (see jo_3d_grid_run()), the others (through the near plane, very
 *  far or big and partly out of the screen) by jo_3d_emit_part_of(); the smaller copy of the texture of each strip far away,
 *  half as many cells on a side when a cell is smaller than JO_3D_GRID_LOD_PIXELS
 *  @param cell Size of a cell (units)
 */
static bool                                 jo_3d_emit_grid(jo_3d_cpu_context * const ctx, jo_3d_vertex * const v[4], const int cell,
                                                            const jo_fixed near_z, const jo_vdp1_window * const w, const int right,
                                                            const int bottom, const jo_3d_polygon * const p, const jo_3d_polygon_attribute * const a,
                                                            jo_vdp1_command * const commands, unsigned short * const keys,
                                                            const unsigned int reserved, unsigned int * const used,
                                                            jo_3d_light_context * const light, jo_3d_clip_context * const context)
{
    jo_3d_grid                              g;
    jo_vdp1_command                         model;
    jo_fixed                                view[4][3];
    jo_fixed                                rows[2][JO_3D_GRID_MAX + 1][3];
    jo_fixed                                sub[2][JO_3D_GRID_ROW_MAX][3];
    jo_fixed                                ends[2][3];
    jo_fixed                                end_steps[2][3];
    jo_fixed                                step[3];
    jo_fixed                                t;
    jo_fixed                                f;
    jo_fixed                                part_fraction;
    jo_fixed                                part_step;
    jo_fixed                                zmin;
    jo_fixed                                zmax;
    jo_3d_vertex                            points[2][JO_3D_GRID_MAX + 1];
    jo_3d_vertex                            sub_points[2][JO_3D_GRID_ROW_MAX];
    unsigned short                          colors[2][JO_3D_GRID_MAX + 1];
    unsigned short                          table[4];
    unsigned short                          part_colors[4];
    const jo_texture_definition             *tile_texture;
    unsigned int                            strip_all;
    unsigned int                            strip_any;
    unsigned int                            run_words[4];
    unsigned int                            any;
    unsigned char                           special[JO_3D_GRID_RUN_MAX];
    jo_3d_vertex                            *quad[4];
    jo_fixed                                (*source)[3];
    int                                     special_count;
    int                                     previous_parts;
    unsigned int                            row_all[2];
    unsigned int                            row_any[2];
    jo_fixed                                row_zmin[2];
    jo_fixed                                row_zmax[2];
    int                                     n;
    bool                                    reused;
    unsigned int                            words;
    unsigned int                            borders;
    bool                                    gouraud;
    bool                                    flat;
    bool                                    result;
    int                                     nu;
    int                                     nv;
    int                                     row;
    int                                     top;
    int                                     size;
    int                                     parts;
    int                                     count;
    int                                     th;
    int                                     first;
    int                                     r;
    int                                     i;
    int                                     j;
    int                                     k;
    int                                     tx;
    int                                     ty;
    int                                     sub_row;
    int                                     sub_top;
    int                                     level;

    jo_3d_ready_clip_context(ctx, w, right, bottom, context);
    for (JO_ZERO(k); k < 4; ++k)
        jo_3d_vertex_view(ctx, v[k], w, context->inverse_pd, view[k]);
    // (seen from its back: one plane, nothing to draw (none of its points computed); both planes, its cells mirrored like
    // jo_3d_emit_polygon() does)
    g.mirrored = jo_3d_view_back_face(ctx, (const jo_fixed (*)[3])view);
    if (g.mirrored && a->plane == JO_3D_SINGLE_PLANE)
        return (true);
    nu = jo_3d_grid_cells(view[0], view[1], view[3], view[2], cell);
    nv = jo_3d_grid_cells(view[0], view[3], view[1], view[2], cell);
    // (far away: half as many cells on a side while a cell is smaller than JO_3D_GRID_LOD_PIXELS on the screen)
    if (!((v[0]->zc | v[1]->zc | v[2]->zc | v[3]->zc) & (JO_3D_CODE_NEAR | JO_3D_CODE_VIEW | JO_3D_CODE_GUARD)))
    {
        size = JO_MAX(JO_MAX(JO_ABS(JO_3D_VERTEX_X(v[1]) - JO_3D_VERTEX_X(v[0])), JO_ABS(JO_3D_VERTEX_Y(v[1]) - JO_3D_VERTEX_Y(v[0]))),
                      JO_MAX(JO_ABS(JO_3D_VERTEX_X(v[2]) - JO_3D_VERTEX_X(v[3])), JO_ABS(JO_3D_VERTEX_Y(v[2]) - JO_3D_VERTEX_Y(v[3]))));
        while (nu > 1 && size < nu * JO_3D_GRID_LOD_PIXELS)
            nu = JO_DIV_BY_2(nu + 1);
        size = JO_MAX(JO_MAX(JO_ABS(JO_3D_VERTEX_X(v[3]) - JO_3D_VERTEX_X(v[0])), JO_ABS(JO_3D_VERTEX_Y(v[3]) - JO_3D_VERTEX_Y(v[0]))),
                      JO_MAX(JO_ABS(JO_3D_VERTEX_X(v[2]) - JO_3D_VERTEX_X(v[1])), JO_ABS(JO_3D_VERTEX_Y(v[2]) - JO_3D_VERTEX_Y(v[1]))));
        while (nv > 1 && size < nv * JO_3D_GRID_LOD_PIXELS)
            nv = JO_DIV_BY_2(nv + 1);
    }
    gouraud = (a->draw_mode & JO_VDP1_COLOR_CALC_GOURAUD) != 0;
    flat = !gouraud;
    if (gouraud && ctx->light_detail == JO_NULL)
    {
        jo_3d_read_gouraud_table((unsigned short)(a->gouraud_table + ctx->gouraud_offset), table);
        flat = table[0] == table[1] && table[0] == table[2] && table[0] == table[3];
    }
    jo_3d_set_forced_key(ctx, v, a);
    jo_3d_init_parts(&g.s, ctx, near_z, w, right, bottom, p, a, commands, keys, reserved, used, light, context);
    g.texture = &__jo_sprite_def[a->texture_id];
    g.tiles = jo_3d_tiles_of(a->texture_id);
    for (JO_ZERO(k); k < 2; ++k)
        if (JO_3D_TILE_LEVEL_COUNT(g.tiles) > k)
        {
            tile_texture = jo_3d_tile_level(g.tiles, k, &th, &first);
            g.tile_step[k] = (unsigned int)JO_DIV_BY_8(th * jo_3d_tile_line_bytes(tile_texture)) << 16;
            g.tile_base[k] = (((unsigned int)tile_texture->adr << 16) | ((unsigned int)JO_DIV_BY_8(tile_texture->width) << 8) | (unsigned int)th) +
                             (unsigned int)first * g.tile_step[k];
        }
    g.projection.pd_high = *ctx->projection_distance >> 16;
    g.projection.pd_low = *ctx->projection_distance << 16;
    g.projection.clamp_z = JO_DIV_BY_8(near_z);
    g.projection.near_z = near_z;
    g.projection.cx = JO_3D_WINDOW_CX(w);
    g.projection.cy = JO_3D_WINDOW_CY(w);
    g.projection.right = right;
    g.projection.bottom = bottom;
    g.projection.far_right = g.projection.cx + JO_3D_CLAMPED_CELL_LIMIT;
    g.projection.far_left = g.projection.cx - JO_3D_CLAMPED_CELL_LIMIT;
    g.projection.far_bottom = g.projection.cy + JO_3D_CLAMPED_CELL_LIMIT;
    g.projection.far_top = g.projection.cy - JO_3D_CLAMPED_CELL_LIMIT;
    g.projection.view_step = sizeof(view[0]);
    g.projection.out_step = sizeof(points[0][0]);
    g.grow = !jo_3d_reads_frame_buffer(a->draw_mode);
    g.shaded = gouraud && !flat;
    // (the usual cells: not lit, no mirror, no front layer, sorted on their centers or on the key of the whole polygon)
    g.fast = !ctx->mirror && ctx->front_shift < 0 && !jo_3d_is_lit(a) &&
             (ctx->forced_key >= 0 || (a->sort & JO_3D_SORT_MASK) == JO_3D_SORT_CENTER);
    // The words of the commands of the lean cells (see jo_3d_emit_polygon()): a lit polygon, one light for all its cells (one
    // normal), applied once
    model.pmod = (unsigned short)(a->draw_mode | ctx->clip_mode | __jo_3d_high_speed_shrink);
    if ((a->direction & JO_VDP1_H_FLIP) && __jo_sprite_end_codes[a->texture_id])
        model.pmod |= JO_VDP1_END_CODE_DISABLE;
    model.colr = a->color;
    model.grda = (model.pmod & JO_VDP1_COLOR_CALC_GOURAUD) && a->gouraud_table != 0 ? (unsigned short)(a->gouraud_table + ctx->gouraud_offset) : 0;
    if (jo_3d_is_lit(a))
        jo_3d_apply_light(&model, light, p, a);
    g.l.ctrl = (unsigned int)(JO_VDP1_CMD_DISTORTED_SPRITE | (a->direction & JO_VDP1_DIRECTION_FLIP_MASK)) << 16;
    g.l.mode_inside = ((unsigned int)(model.pmod | (ctx->clip_mode == 0 ? JO_VDP1_PRE_CLIPPING_DISABLE : 0)) << 16) | model.colr;
    g.l.mode_clipped = ((unsigned int)model.pmod << 16) | model.colr;
    g.l.grda = (unsigned int)model.grda << 16;
    g.l.near_key = ctx->forced_key >= 0 ? ctx->forced_key : *ctx->near_z;
    g.l.key_mask = ctx->forced_key >= 0 ? 0 : ~JO_3D_CODE_MASK;
    g.l.depth_bias = *ctx->depth_bias;
    g.l.keys_end = &keys[reserved];
    g.l.ctx = ctx;
    g.lean = !ctx->mirror && ctx->front_shift < 0 && (ctx->forced_key >= 0 || (a->sort & JO_3D_SORT_MASK) == JO_3D_SORT_CENTER) &&
             !g.shaded && !jo_3d_lean_cells_off(ctx);
    words = ((unsigned int)g.texture->adr << 16) | g.texture->size;
    // (the edges A-D and B-C: a step for each row; the points of a row: a step from its end on A-D)
    t = jo_3d_grid_inverse[nv] >> 12;
    f = jo_3d_grid_inverse[nu] >> 12;
    for (JO_ZERO(k); k < 3; ++k)
    {
        ends[0][k] = view[0][k];
        ends[1][k] = view[1][k];
        end_steps[0][k] = jo_fixed_mult(view[3][k] - view[0][k], t);
        end_steps[1][k] = jo_fixed_mult(view[2][k] - view[1][k], t);
    }
    result = true;
    JO_ZERO(previous_parts);
    for (JO_ZERO(j); j <= nv && result; ++j)
    {
        // The row j: its ends on the edges A-D and B-C, its points between them
        row = j & 1;
        if (j == nv)
            for (JO_ZERO(k); k < 3; ++k)
            {
                ends[0][k] = view[3][k];
                ends[1][k] = view[2][k];
            }
        for (JO_ZERO(k); k < 3; ++k)
        {
            step[k] = jo_fixed_mult(ends[1][k] - ends[0][k], f);
            rows[row][0][k] = ends[0][k];
            rows[row][nu][k] = ends[1][k];
        }
        for (source = rows[row], i = 1; i < nu; ++i, ++source)
        {
            source[1][0] = source[0][0] + step[0];
            source[1][1] = source[0][1] + step[1];
            source[1][2] = source[0][2] + step[2];
        }
        for (JO_ZERO(k); k < 3; ++k)
        {
            ends[0][k] += end_steps[0][k];
            ends[1][k] += end_steps[1][k];
        }
        __jo_3d_grid_project_loop((const jo_fixed (*)[3])rows[row], nu + 1, points[row], &g.projection);
        // (the corners of the polygon in front of the near plane: as they were projected, the same as the polygons next to it)
        if (j == 0 || j == nv)
        {
            if (!(v[j == 0 ? 0 : 3]->zc & (JO_3D_CODE_NEAR | JO_3D_CODE_VIEW | JO_3D_CODE_GUARD)))
                points[row][0] = *v[j == 0 ? 0 : 3];
            if (!(v[j == 0 ? 1 : 2]->zc & (JO_3D_CODE_NEAR | JO_3D_CODE_VIEW | JO_3D_CODE_GUARD)))
                points[row][nu] = *v[j == 0 ? 1 : 2];
        }
        if (g.shaded)
            for (JO_ZERO(i); i <= nu; ++i)
                colors[row][i] = jo_3d_shade_color(ctx, table, (i * jo_3d_grid_inverse[nu]) >> 12,
                                                   (j * jo_3d_grid_inverse[nv]) >> 12);
        // (its outcodes and depths, for the strips above and under it: its depths go from one end to the other)
        strip_all = ~0u;
        JO_ZERO(strip_any);
        for (JO_ZERO(i); i <= nu; ++i)
        {
            strip_all &= (unsigned int)points[row][i].zc;
            strip_any |= (unsigned int)points[row][i].zc;
        }
        row_all[row] = strip_all;
        row_any[row] = strip_any;
        row_zmin[row] = JO_MIN(points[row][0].zc, points[row][nu].zc);
        row_zmax[row] = JO_MAX(points[row][0].zc, points[row][nu].zc);
        if (j == 0)
            continue;
        // The strip between the rows j - 1 and j: its codes and depths, its smaller copy of the texture (its cells have about the
        // same size on the screen)
        top = row ^ 1;
        strip_all = row_all[top] & row_all[row];
        strip_any = row_any[top] | row_any[row];
        zmin = JO_MIN(row_zmin[top], row_zmin[row]);
        zmax = JO_MAX(row_zmax[top], row_zmax[row]);
        if (strip_all & (JO_3D_CODE_SCREEN | JO_3D_CODE_NEAR))
        {
            JO_ZERO(previous_parts);
            continue;
        }
        strip_any &= JO_3D_CODE_MASK;
        parts = jo_3d_grid_strip_parts(&g, points[top], points[row], nu, strip_any, zmin & ~JO_3D_CODE_MASK, zmax & ~JO_3D_CODE_MASK);
        // (the first row of parts of the strip: the last one of the strip above, cut the same way)
        reused = parts == previous_parts;
        previous_parts = parts;
        if (parts == 1)
        {
            run_words[0] = words;
            if (__jo_3d_texture_flags[a->texture_id] & JO_3D_TEXTURE_HAS_MIPMAPS)
            {
                i = JO_DIV_BY_2(nu);
                k = jo_3d_mipmap(a->texture_id,
                                 JO_MAX(JO_ABS(JO_3D_VERTEX_X(&points[top][i + 1]) - JO_3D_VERTEX_X(&points[top][i])),
                                        JO_ABS(JO_3D_VERTEX_Y(&points[top][i + 1]) - JO_3D_VERTEX_Y(&points[top][i]))),
                                 JO_MAX(JO_ABS(JO_3D_VERTEX_X(&points[row][i]) - JO_3D_VERTEX_X(&points[top][i])),
                                        JO_ABS(JO_3D_VERTEX_Y(&points[row][i]) - JO_3D_VERTEX_Y(&points[top][i]))));
                run_words[0] = ((unsigned int)__jo_sprite_def[k].adr << 16) | __jo_sprite_def[k].size;
            }
            for (JO_ZERO(k); k < 4; ++k)
                g.l.words[k] = run_words[0];
            result = jo_3d_grid_run(&g, points[top], points[row], nu, (j == 1 ? 1u : 0u) | (j == nv ? 4u : 0u), true, special,
                                    &special_count);
            // The cells left: very far out of the screen, or big and partly out of it (clipped, or cut along its lines where it
            // leaves the screen, see jo_3d_emit_part_of()), or not lean
            for (JO_ZERO(r); r < special_count && result; ++r)
            {
                i = special[r];
                if (g.shaded)
                {
                    part_colors[0] = colors[top][i];
                    part_colors[1] = colors[top][i + 1];
                    part_colors[2] = colors[row][i + 1];
                    part_colors[3] = colors[row][i];
                }
                borders = (j == 1 ? 1u : 0u) | (i == nu - 1 ? 2u : 0u) | (j == nv ? 4u : 0u) | (i == 0 ? 8u : 0u);
                quad[0] = &points[top][i];
                quad[1] = &points[top][i + 1];
                quad[2] = &points[row][i + 1];
                quad[3] = &points[row][i];
                any = (unsigned int)(quad[0]->zc | quad[1]->zc | quad[2]->zc | quad[3]->zc);
                if ((any & (JO_3D_CODE_NEAR | JO_3D_CODE_GUARD)) || ((any & JO_3D_CODE_SCREEN) && jo_3d_part_is_big(quad)))
                    result = jo_3d_emit_part_of(&g.s, &points[top][i], &points[row][i], (const jo_fixed (*)[3])&rows[top][i],
                                                (const jo_fixed (*)[3])&rows[row][i], g.shaded ? part_colors : JO_NULL, g.texture, 0,
                                                g.texture->height, 0, g.grow ? (g.lean ? JO_3D_GRID_ALL_EDGES : borders) : 0u);
                else
                    result = jo_3d_grid_cell(&g, quad[0], quad[1], quad[2], quad[3], run_words[0], g.shaded ? part_colors : JO_NULL, borders);
            }
            continue;
        }
        // The strip in parts: rows of points between its 2 rows, parts points between their points (the points of the 2 rows
        // kept), each part with its tile; the steps from a point to the next 1/2 or 1/4 of a cell (shifts)
        count = parts * nu + 1;
        level = parts == 4 ? 1 : 0;
        for (r = reused ? 1 : 0; r <= parts && result; ++r)
        {
            sub_row = r & 1;
            if (r == 0 || r == parts)
            {
                // (the rows of the strip: their points, the points between them)
                source = rows[r == 0 ? top : row];
                for (JO_ZERO(i); i <= nu; ++i)
                    for (JO_ZERO(k); k < 3; ++k)
                        sub[sub_row][i * parts][k] = source[i][k];
            }
            else
                // (a row between: its points on the lines of cells one step under the points above)
                for (JO_ZERO(i); i <= nu; ++i)
                    for (JO_ZERO(k); k < 3; ++k)
                        sub[sub_row][i * parts][k] = sub[sub_row ^ 1][i * parts][k] +
                                                     (parts == 4 ? JO_DIV_BY_4(rows[row][i][k] - rows[top][i][k]) :
                                                                   JO_DIV_BY_2(rows[row][i][k] - rows[top][i][k]));
            for (JO_ZERO(i); i < nu; ++i)
                for (JO_ZERO(k); k < 3; ++k)
                {
                    part_step = parts == 4 ? JO_DIV_BY_4(sub[sub_row][(i + 1) * parts][k] - sub[sub_row][i * parts][k]) :
                                             JO_DIV_BY_2(sub[sub_row][(i + 1) * parts][k] - sub[sub_row][i * parts][k]);
                    for (tx = 1; tx < parts; ++tx)
                        sub[sub_row][i * parts + tx][k] = sub[sub_row][i * parts + tx - 1][k] + part_step;
                }
            if (r == 0 || r == parts)
            {
                // (only the points between the points of the row: these ones are projected)
                g.projection.view_step = parts * (int)sizeof(sub[0][0]);
                g.projection.out_step = parts * (int)sizeof(sub_points[0][0]);
                for (tx = 1; tx < parts; ++tx)
                    __jo_3d_grid_project_loop((const jo_fixed (*)[3])&sub[sub_row][tx], nu, &sub_points[sub_row][tx], &g.projection);
                g.projection.view_step = sizeof(sub[0][0]);
                g.projection.out_step = sizeof(sub_points[0][0]);
                for (JO_ZERO(i); i <= nu; ++i)
                    sub_points[sub_row][i * parts] = points[r == 0 ? top : row][i];
            }
            else
                __jo_3d_grid_project_loop((const jo_fixed (*)[3])sub[sub_row], count, sub_points[sub_row], &g.projection);
            if (r == 0)
                continue;
            // The parts between the rows of parts r - 1 and r: the tiles of their row (in the order of the points, see
            // jo_3d_band_texture() for the flips)
            sub_top = sub_row ^ 1;
            ty = g.s.flip_y ? parts - r : r - 1;
            for (JO_ZERO(k); k < 4; ++k)
            {
                tx = k & (parts - 1);
                run_words[k] = g.tile_base[level] + (unsigned int)(ty * parts + (g.s.flip_x ? parts - 1 - tx : tx)) * g.tile_step[level];
                g.l.words[k] = run_words[k];
            }
            // (the edges of the polygon and of the strip: the strips next to it can have other parts, see jo_3d_grow_borders())
            result = jo_3d_grid_run(&g, sub_points[sub_top], sub_points[sub_row], count - 1, (r == 1 ? 1u : 0u) | (r == parts ? 4u : 0u),
                                    true, special, &special_count);
            for (JO_ZERO(n); n < special_count && result; ++n)
            {
                i = special[n];
                k = i & (parts - 1);
                if (g.shaded)
                {
                    const unsigned int scale = parts == 4 ? 1u : 2u;
                    const unsigned int du = jo_3d_grid_inverse[nu] * scale;
                    const unsigned int dv = jo_3d_grid_inverse[nv] * scale;
                    const jo_fixed u0 = (i * du) >> 14;
                    const jo_fixed u1 = ((i + 1) * du) >> 14;

                    t = (((j - 1) * parts + r - 1) * dv) >> 14;
                    part_fraction = (((j - 1) * parts + r) * dv) >> 14;
                    part_colors[0] = jo_3d_shade_color(ctx, table, u0, t);
                    part_colors[1] = jo_3d_shade_color(ctx, table, u1, t);
                    part_colors[2] = jo_3d_shade_color(ctx, table, u1, part_fraction);
                    part_colors[3] = jo_3d_shade_color(ctx, table, u0, part_fraction);
                }
                borders = (r == 1 ? 1u : 0u) | (i == count - 2 ? 2u : 0u) | (r == parts ? 4u : 0u) | (i == 0 ? 8u : 0u);
                // (very far out of the screen in front of the near plane, or big and partly out of it (the VDP1 would draw all its
                // pixels): clipped or cut with the lines of its tile, see jo_3d_emit_part_of())
                quad[0] = &sub_points[sub_top][i];
                quad[1] = &sub_points[sub_top][i + 1];
                quad[2] = &sub_points[sub_row][i + 1];
                quad[3] = &sub_points[sub_row][i];
                any = (unsigned int)(quad[0]->zc | quad[1]->zc | quad[2]->zc | quad[3]->zc);
                if ((any & (JO_3D_CODE_NEAR | JO_3D_CODE_GUARD)) || ((any & JO_3D_CODE_SCREEN) && jo_3d_part_is_big(quad)))
                {
                    tile_texture = jo_3d_tile_level(g.tiles, level, &th, &first);
                    tx = g.s.flip_x ? parts - 1 - k : k;
                    result = jo_3d_emit_part_of(&g.s, &sub_points[sub_top][i], &sub_points[sub_row][i], (const jo_fixed (*)[3])&sub[sub_top][i],
                                                (const jo_fixed (*)[3])&sub[sub_row][i], g.shaded ? part_colors : JO_NULL, tile_texture,
                                                first + ty * parts + tx, th, run_words[k], g.grow ? (g.lean ? JO_3D_GRID_ALL_EDGES : borders) : 0u);
                }
                else
                    result = jo_3d_grid_cell(&g, &sub_points[sub_top][i], &sub_points[sub_top][i + 1], &sub_points[sub_row][i + 1],
                                             &sub_points[sub_row][i], run_words[k], g.shaded ? part_colors : JO_NULL, borders);
            }
        }
    }

    jo_3d_end_parts(ctx, v);
    return (result);
}

/** @brief Draw a polygon in bands of the lines of its texture (see jo_3d_band_count()): the points of its edges A-D and B-C at
 *  each band in the view space, projected (its own corners kept as they were projected: the same as the polygons next to
 *  it), each band with its lines of the texture (their address and their count: no copy), its gouraud colors, its own
 *  sort key; the edges on the edges of the polygon 1 pixel bigger (see jo_3d_grow_borders(): its new points on its edges are
 *  not exactly on the edges of the polygons next to it)
 *  @param n Bands
 */
static bool                                 jo_3d_emit_bands(jo_3d_cpu_context * const ctx, jo_3d_vertex * const v[4], const int n,
                                                                      const jo_fixed near_z, const jo_vdp1_window * const w, const int right,
                                                                      const int bottom, const jo_3d_polygon * const p,
                                                                      const jo_3d_polygon_attribute * const a, jo_vdp1_command * const commands,
                                                                      unsigned short * const keys, const unsigned int reserved,
                                                                      unsigned int * const used, jo_3d_light_context * const light,
                                                                      jo_3d_clip_context * const context, const bool turned)
{
    const jo_texture_definition             *texture;
    jo_3d_vertex                            edge[JO_3D_BANDS_MAX + 1][2];
    jo_fixed                                points[JO_3D_BANDS_MAX + 1][2][3];
    jo_fixed                                view[4][3];
    unsigned short                          colors[JO_3D_BANDS_MAX + 1][2];
    unsigned short                          table[4];
    unsigned short                          part_colors[4];
    jo_3d_subdivision                       s;
    unsigned int                            band_step;
    unsigned int                            borders;
    bool                                    gouraud;
    bool                                    flat;
    bool                                    grow;
    bool                                    result;
    jo_fixed                                t;
    int                                     lines;
    int                                     band;
    int                                     j;
    int                                     k;

    jo_3d_ready_clip_context(ctx, w, right, bottom, context);
    for (JO_ZERO(k); k < 4; ++k)
        jo_3d_vertex_view(ctx, v[k], w, context->inverse_pd, view[k]);
    gouraud = (a->draw_mode & JO_VDP1_COLOR_CALC_GOURAUD) != 0;
    if (gouraud)
    {
        jo_3d_read_gouraud_table((unsigned short)(a->gouraud_table + ctx->gouraud_offset), table);
        // (the turned copy: the corners D, A, B, C)
        if (turned)
        {
            part_colors[0] = table[3];
            table[3] = table[2];
            table[2] = table[1];
            table[1] = table[0];
            table[0] = part_colors[0];
        }
    }
    flat = !gouraud || (table[0] == table[1] && table[0] == table[2] && table[0] == table[3]);
    // Band counts are powers of two, so the step and the line count are exact.
    const jo_fixed band_fraction = jo_3d_grid_inverse[n] >> 12;
    // The points of the edges A-D (left) and B-C (right) at each band (its own corners: as they were projected)
    for (JO_ZERO(j); j <= n; ++j)
    {
        t = j * band_fraction;
        for (JO_ZERO(k); k < 3; ++k)
        {
            points[j][0][k] = view[0][k] + jo_fixed_mult(view[3][k] - view[0][k], t);
            points[j][1][k] = view[1][k] + jo_fixed_mult(view[2][k] - view[1][k], t);
        }
        if (j == 0 || j == n)
        {
            jo_3d_copy_texture_vertex(&edge[j][0], v[j == 0 ? 0 : 3], right, bottom, jo_3d_texture_guard_band(ctx));
            jo_3d_copy_texture_vertex(&edge[j][1], v[j == 0 ? 1 : 2], right, bottom, jo_3d_texture_guard_band(ctx));
        }
        else
            jo_3d_project_points(edge[j], (const jo_fixed (*)[3])points[j], 2, near_z, w, right, bottom, jo_3d_texture_guard_band(ctx),
                                 *ctx->projection_distance);
        if (gouraud)
            jo_3d_subdivision_row_colors(colors[j], table, flat, t, JO_FIXED_1, 1, j);
    }
    jo_3d_set_forced_key(ctx, v, a);
    texture = &__jo_sprite_def[jo_3d_band_texture(v, (unsigned int)(v[0]->zc | v[1]->zc | v[2]->zc | v[3]->zc), a)];
    lines = (texture->height * band_fraction) >> 16;
    band_step = (unsigned int)JO_DIV_BY_8(lines * jo_3d_tile_line_bytes(texture)) << 16;
    grow = !jo_3d_reads_frame_buffer(a->draw_mode);
    // (the bands are the tiles of a sprite of one column)
    jo_3d_init_parts(&s, ctx, near_z, w, right, bottom, p, a, commands, keys, reserved, used, light, context);
    result = true;
    for (JO_ZERO(j); j < n && result; ++j)
    {
        if (gouraud)
        {
            part_colors[0] = colors[j][0];
            part_colors[1] = colors[j][1];
            part_colors[2] = colors[j + 1][1];
            part_colors[3] = colors[j + 1][0];
        }
        // (the vertical flip: the bands of the texture read from its bottom)
        band = s.flip_y ? n - 1 - j : j;
        borders = grow ? (2u | 8u | (j == 0 ? 1u : 0u) | (j == n - 1 ? 4u : 0u)) : 0u;
        result = jo_3d_emit_part_of(&s, edge[j], edge[j + 1], (const jo_fixed (*)[3])points[j], (const jo_fixed (*)[3])points[j + 1],
                                    gouraud ? part_colors : JO_NULL, texture, band, lines,
                                    (((unsigned int)texture->adr << 16) | ((unsigned int)JO_DIV_BY_8(texture->width) << 8) | (unsigned int)lines) +
                                    (unsigned int)band * band_step, borders);
    }
    jo_3d_end_parts(ctx, v);
    return (result);
}

/** @brief The drawing of the polygons of the textures that repeat (jo_3d_emit_grid()): set by jo_3d_set_texture_grid(), a game
 *  without such a texture has not the code of the grids in its program (removed by the link: the high work RAM to the game) */
static bool                                 (*__jo_3d_grid_emitter)(jo_3d_cpu_context * const, jo_3d_vertex * const [4], const int,
                                                                    const jo_fixed, const jo_vdp1_window * const, const int, const int,
                                                                    const jo_3d_polygon * const, const jo_3d_polygon_attribute * const,
                                                                    jo_vdp1_command * const, unsigned short * const, const unsigned int,
                                                                    unsigned int * const, jo_3d_light_context * const,
                                                                    jo_3d_clip_context * const) = JO_NULL;

/** @brief Draw a polygon in bands (see jo_3d_band_count()): the bands of its texture, or of the copy of its texture turned by
 *  90 degrees (JO_3D_BANDS_TURNED, see jo_3d_set_texture_bands_turned()) from its corners D, A, B, C (the same winding), its
 *  flips swapped (the columns of the texture are the lines of the copy)
 *  @param level Bands, with JO_3D_BANDS_TURNED
 */
static __attribute__((noinline)) bool       jo_3d_emit_banded_polygon(jo_3d_cpu_context * const ctx, jo_3d_vertex * const v[4], const int level,
                                                                      const jo_fixed near_z, const jo_vdp1_window * const w, const int right,
                                                                      const int bottom, const jo_3d_polygon * const p,
                                                                      const jo_3d_polygon_attribute * const a, jo_vdp1_command * const commands,
                                                                      unsigned short * const keys, const unsigned int reserved,
                                                                      unsigned int * const used, jo_3d_light_context * const light,
                                                                      jo_3d_clip_context * const context)
{
    jo_3d_polygon_attribute                 turned;
    jo_3d_vertex                            *corners[4];

    if (level & JO_3D_GRID_LEVEL)
        return (__jo_3d_grid_emitter(ctx, v, __jo_3d_tiles[a->texture_id]->cell, near_z, w, right, bottom, p, a, commands, keys, reserved,
                                     used, light, context));
    if (!(level & JO_3D_BANDS_TURNED))
        return (jo_3d_emit_bands(ctx, v, level, near_z, w, right, bottom, p, a, commands, keys, reserved, used, light, context, false));
    turned = *a;
    turned.texture_id = __jo_3d_tiles[a->texture_id]->sprite[0];
    turned.direction = (unsigned short)((a->direction & ~JO_VDP1_DIRECTION_FLIP_MASK) | ((a->direction & 0x10) ? 0x20 : 0) |
                                        ((a->direction & 0x20) ? 0x10 : 0));
    corners[0] = v[3];
    corners[1] = v[0];
    corners[2] = v[1];
    corners[3] = v[2];
    return (jo_3d_emit_bands(ctx, corners, level & ~JO_3D_BANDS_TURNED, near_z, w, right, bottom, p, &turned, commands, keys, reserved, used,
                             light, context, true));
}

/** @brief The tiles of a 16 colors texture (see jo_3d_set_texture_subdivision()): 2 pixels per byte, the same table */
static bool                                 jo_3d_set_texture_subdivision_4bits(const int sprite_id, jo_3d_texture_tiles * const tiles,
                                                                            const jo_texture_definition * const texture,
                                                                            const unsigned char * const pixels)
{
    unsigned char                           *data;
    int                                     n;
    int                                     level;
    int                                     i;
    int                                     j;
    int                                     y;
    int                                     id;
    int                                     tw;
    int                                     th;

    for (level = 0, n = 2; level < JO_3D_TILE_LEVELS; ++level, n *= 2)
    {
        // The width of a texture is a multiple of 8 pixels, and a tile starts at a multiple of 8 bytes (the unit of the
        // addresses of the VDP1); a part of a tile of 8 pixels (4 bytes a line) starts at an even line (see
        // jo_3d_cell_texture_words(); 16 pixels at least before: the doors of a level, 16 pixels wide strips,
        // had no tiles, cut by the near plane they got their whole texture: the texture squashed)
        tw = texture->width / n;
        th = texture->height / n;
        // (tiles of 8 pixels at every level: the 4 x 4 tiles of a texture of 32 pixels too)
        if (JO_MOD_POW2(tw, 8) != 0 || tw == 0 || th == 0 || JO_MOD_POW2(th * tw / 2, 8) != 0)
            break;
        // The tiles one under the other: tile (i, j) from the line (j * n + i) * th
        data = (unsigned char *)jo_malloc(tw * th * n * n / 2);
        if (data == JO_NULL)
            break;
        for (JO_ZERO(j); j < n; ++j)
            for (JO_ZERO(i); i < n; ++i)
                for (JO_ZERO(y); y < th; ++y)
                    jo_memcpy(data + ((j * n + i) * th + y) * (tw / 2), pixels + (j * th + y) * (texture->width / 2) + i * (tw / 2), tw / 2);
        id = __jo_sprite_add_4bits(data, tw, th * n * n, __jo_sprite_lut[sprite_id]);
        jo_free(data);
        if (id < 0)
            break;
        tiles->sprite[level] = (unsigned short)id;
        tiles->levels = level + 1;
    }
    return (tiles->levels != 0);
}

/** @brief The tiles of a 256 colors texture (see jo_3d_set_texture_subdivision()): a byte per pixel, drawn with the bank
 *  of the polygon (its palette) */
static bool                                 jo_3d_set_texture_subdivision_8bits(jo_3d_texture_tiles * const tiles,
                                                                            const jo_texture_definition * const texture,
                                                                            const unsigned char * const pixels)
{
    jo_img_8bits                            img;
    unsigned char                           *data;
    int                                     n;
    int                                     level;
    int                                     i;
    int                                     j;
    int                                     y;
    int                                     id;
    int                                     tw;
    int                                     th;

    for (level = 0, n = 2; level < JO_3D_TILE_LEVELS; ++level, n *= 2)
    {
        // (a line of a tile: a multiple of 8 bytes, the unit of the addresses of the VDP1)
        tw = texture->width / n;
        th = texture->height / n;
        if (JO_MOD_POW2(tw, 8) != 0 || tw == 0 || th == 0)
            break;
        // The tiles one under the other: tile (i, j) from the line (j * n + i) * th
        data = (unsigned char *)jo_malloc(tw * th * n * n);
        if (data == JO_NULL)
            break;
        for (JO_ZERO(j); j < n; ++j)
            for (JO_ZERO(i); i < n; ++i)
                for (JO_ZERO(y); y < th; ++y)
                    jo_memcpy(data + ((j * n + i) * th + y) * tw, pixels + (j * th + y) * texture->width + i * tw, tw);
        img.width = (unsigned short)tw;
        img.height = (unsigned short)(th * n * n);
        img.data = data;
        id = jo_sprite_add_8bits_image(&img);
        jo_free(data);
        if (id < 0)
            break;
        tiles->sprite[level] = (unsigned short)id;
        tiles->levels = level + 1;
    }
    return (tiles->levels != 0);
}

/** @brief Make the tiles of a texture (see jo_3d_set_texture_subdivision()) */
JO_LOW_WORK_RAM_CODE
static bool                                 jo_3d_make_texture_subdivision(const int sprite_id)
{
    jo_3d_texture_tiles                     *tiles;
    const jo_texture_definition             *texture;
    const unsigned short                    *pixels;
    jo_img                                  img;
    int                                     n;
    int                                     level;
    int                                     i;
    int                                     j;
    int                                     y;
    int                                     id;
    int                                     tw;
    int                                     th;

    if (sprite_id < 0 || sprite_id >= JO_MAX_SPRITE)
        return (false);
    if (__jo_3d_tiles[sprite_id] != JO_NULL && JO_3D_TILE_LEVEL_COUNT(__jo_3d_tiles[sprite_id]) != 0)
        return (true);
    // RGB, 256 colors and 16 colors textures (the tiles are copies of parts of the texture in the VRAM, a 16 colors tile
    // uses the color lookup table of the texture, a 256 colors one the bank of the polygon)
    if (__jo_sprite_pic[sprite_id].color_mode != JO_VDP1_TEXTURE_SIZE_SHIFT_32K_COLORS &&
        __jo_sprite_pic[sprite_id].color_mode != JO_VDP1_TEXTURE_SIZE_SHIFT_256_COLORS &&
        __jo_sprite_pic[sprite_id].color_mode != JO_VDP1_TEXTURE_SIZE_SHIFT_16_COLORS)
        return (false);
    // (the entry given back by jo_3d_update_texture_flags() when no tile is made)
    if ((tiles = jo_3d_tiles_for_write(sprite_id)) == JO_NULL)
        return (false);
    texture = &__jo_sprite_def[sprite_id];
    pixels = (const unsigned short *)(JO_VDP1_VRAM + JO_MULT_BY_8(texture->adr));
    if (__jo_sprite_pic[sprite_id].color_mode == JO_VDP1_TEXTURE_SIZE_SHIFT_16_COLORS)
        return (jo_3d_set_texture_subdivision_4bits(sprite_id, tiles, texture, (const unsigned char *)pixels));
    if (__jo_sprite_pic[sprite_id].color_mode == JO_VDP1_TEXTURE_SIZE_SHIFT_256_COLORS)
        return (jo_3d_set_texture_subdivision_8bits(tiles, texture, (const unsigned char *)pixels));
    for (level = 0, n = 2; level < JO_3D_TILE_LEVELS; ++level, n *= 2)
    {
        // The width of a texture is a multiple of 8 pixels
        tw = texture->width / n;
        th = texture->height / n;
        if (JO_MOD_POW2(tw, 8) != 0 || tw == 0 || th == 0)
            break;
        // The tiles one under the other: tile (i, j) from the line (j * n + i) * th
        img.width = tw;
        img.height = th * n * n;
        img.data = (jo_color *)jo_malloc(tw * th * n * n * sizeof(jo_color));
        if (img.data == JO_NULL)
            break;
        for (JO_ZERO(j); j < n; ++j)
            for (JO_ZERO(i); i < n; ++i)
                for (JO_ZERO(y); y < th; ++y)
                    jo_memcpy(img.data + ((j * n + i) * th + y) * tw, pixels + (j * th + y) * texture->width + i * tw, tw * sizeof(jo_color));
        id = jo_sprite_add(&img);
        jo_free(img.data);
        if (id < 0)
            break;
        tiles->sprite[level] = (unsigned short)id;
        tiles->levels = level + 1;
    }
    return (tiles->levels != 0);
}

bool                                        jo_3d_set_texture_subdivision_fine(const int sprite_id)
{
    jo_3d_texture_tiles                     *tiles;
    const jo_texture_definition             *texture;
    unsigned char                           *data;
    jo_img                                  img;
    jo_img_8bits                            img8;
    bool                                    four_bits;
    bool                                    eight_bits;
    int                                     fw;
    int                                     height;
    int                                     id;

    if (sprite_id < 0 || sprite_id >= JO_MAX_SPRITE)
        return (false);
#ifdef JO_DEBUG
    if (__JO_SPRITE_IS_MISSING(sprite_id))
        return (false);
#endif
    if (!jo_3d_make_texture_subdivision(sprite_id))
    {
        jo_3d_update_texture_flags(sprite_id);
        return (false);
    }
    // (the tiles made here: the polygon loop must know it, see jo_3d_set_texture_subdivision())
    jo_3d_update_texture_flags(sprite_id);
    tiles = __jo_3d_tiles[sprite_id];
    if (JO_3D_TILE_LEVEL_COUNT(tiles) != JO_3D_TILE_LEVELS)
        return (JO_3D_TILE_LEVEL_COUNT(tiles) == JO_3D_TILE_FINE_LEVELS);
    texture = &__jo_sprite_def[sprite_id];
    four_bits = __jo_sprite_pic[sprite_id].color_mode == JO_VDP1_TEXTURE_SIZE_SHIFT_16_COLORS;
    eight_bits = __jo_sprite_pic[sprite_id].color_mode == JO_VDP1_TEXTURE_SIZE_SHIFT_256_COLORS;
    if ((fw = jo_3d_fine_tiles_width(texture, __jo_sprite_pic[sprite_id].color_mode)) == 0)
        return (false);
    height = JO_3D_FINE_SPRITE_LINES_PER_8 * JO_DIV_BY_8(texture->height);
    data = (unsigned char *)jo_malloc(four_bits ? fw * height / 2 : eight_bits ? fw * height : fw * height * (int)sizeof(jo_color));
    if (data == JO_NULL)
        return (false);
    jo_3d_fine_tiles_lines(texture, __jo_sprite_pic[sprite_id].color_mode, fw, jo_3d_fine_line_to_buffer, data);
    if (four_bits)
        id = __jo_sprite_add_4bits(data, fw, height, __jo_sprite_lut[sprite_id]);
    else if (eight_bits)
    {
        img8.width = (unsigned short)fw;
        img8.height = (unsigned short)height;
        img8.data = data;
        id = jo_sprite_add_8bits_image(&img8);
    }
    else
    {
        img.width = fw;
        img.height = height;
        img.data = (jo_color *)data;
        id = jo_sprite_add(&img);
    }
    jo_free(data);
    if (id < 0)
        return (false);
    tiles->sprite[JO_3D_TILE_LEVELS] = (unsigned short)id;
    tiles->levels = (unsigned char)((tiles->levels & JO_3D_TILES_WHOLE_SORT) | JO_3D_TILE_FINE_LEVELS);
    return (true);
}

bool                                        jo_3d_set_texture_subdivision(const int sprite_id)
{
    bool                                    result;

    if (sprite_id < 0 || sprite_id >= JO_MAX_SPRITE)
        return (false);
#ifdef JO_DEBUG
    if (__JO_SPRITE_IS_MISSING(sprite_id))
        return (false);
#endif
    result = jo_3d_make_texture_subdivision(sprite_id);
    if (__jo_3d_tiles[sprite_id] != JO_NULL)
        __jo_3d_tiles[sprite_id]->levels &= (unsigned char)~JO_3D_TILES_WHOLE_SORT;
    jo_3d_update_texture_flags(sprite_id);
    return (result);
}

JO_LOW_WORK_RAM_CODE
void                                        jo_3d_set_texture_subdivision_depth(const int sprite_id, const jo_fixed depth)
{
    jo_3d_texture_tiles                     *tiles;

    // (an entry for the setting even before the tiles; 0 without tiles: none)
    if (sprite_id < 0 || sprite_id >= JO_MAX_SPRITE || (depth == 0 && __jo_3d_tiles[sprite_id] == JO_NULL) ||
        (tiles = jo_3d_tiles_for_write(sprite_id)) == JO_NULL)
        return;
#ifdef JO_DEBUG
    if (__JO_SPRITE_IS_MISSING(sprite_id))
        return;
#endif
    tiles->depth = depth;
    jo_3d_update_texture_flags(sprite_id);
}

void                                        jo_3d_set_fewer_parts(const bool enabled)
{
    *(volatile bool *)JO_CACHE_THROUGH(&__jo_3d_fewer_parts) = enabled;
}

void                                        jo_3d_set_texture_subdivision_error(const int sprite_id, const int pixels)
{
    jo_3d_texture_tiles                     *tiles;

    // (an entry for the setting even before the tiles; 0 without tiles: none)
    if (sprite_id < 0 || sprite_id >= JO_MAX_SPRITE || (pixels <= 0 && __jo_3d_tiles[sprite_id] == JO_NULL) ||
        (tiles = jo_3d_tiles_for_write(sprite_id)) == JO_NULL)
        return;
#ifdef JO_DEBUG
    if (__JO_SPRITE_IS_MISSING(sprite_id))
        return;
#endif
    tiles->error = (unsigned char)JO_MIN(JO_MAX(pixels, 0), 255);
    jo_3d_update_texture_flags(sprite_id);
}

void                                        jo_3d_set_texture_bands(const int sprite_id, const bool enabled)
{
    jo_3d_texture_tiles                     *tiles;

    if (sprite_id < 0 || sprite_id >= JO_MAX_SPRITE || (!enabled && __jo_3d_tiles[sprite_id] == JO_NULL))
        return;
#ifdef JO_DEBUG
    if (__JO_SPRITE_IS_MISSING(sprite_id))
        return;
#endif
    // (a texture whose height can't be cut in bands: none)
    if (enabled && (__jo_sprite_def[sprite_id].height < 2 || JO_MOD_POW2(__jo_sprite_def[sprite_id].height, 2) != 0))
        return;
    if ((tiles = jo_3d_tiles_for_write(sprite_id)) == JO_NULL)
        return;
    if (enabled)
        tiles->levels |= JO_3D_TILES_BANDS;
    else
        tiles->levels &= (unsigned char)~JO_3D_TILES_BANDS;
    jo_3d_update_texture_flags(sprite_id);
}

bool                                        jo_3d_set_texture_bands_turned(const int sprite_id)
{
    jo_3d_texture_tiles                     *tiles;
    const jo_texture_definition             *texture;
    const unsigned char                     *pixels;
    unsigned char                           *data;
    jo_img                                  img;
    jo_img_8bits                            img8;
    int                                     mode;
    int                                     width;
    int                                     height;
    int                                     x;
    int                                     y;
    int                                     id;
    int                                     texel;

    if (sprite_id < 0 || sprite_id >= JO_MAX_SPRITE)
        return (false);
#ifdef JO_DEBUG
    if (__JO_SPRITE_IS_MISSING(sprite_id))
        return (false);
#endif
    jo_3d_set_texture_bands(sprite_id, true);
    tiles = __jo_3d_tiles[sprite_id];
    if (tiles == JO_NULL || !(tiles->levels & JO_3D_TILES_BANDS) || JO_3D_TILE_LEVEL_COUNT(tiles) != 0)
        return (false);
    if (tiles->levels & JO_3D_TILES_TURNED)
        return (true);
    texture = &__jo_sprite_def[sprite_id];
    mode = __jo_sprite_pic[sprite_id].color_mode;
    width = texture->width;
    height = texture->height;
    // (the lines of the copy: the columns of the texture, a multiple of 8 pixels (16 for 16 colors: 8 bytes))
    if (JO_MOD_POW2(height, mode == JO_VDP1_TEXTURE_SIZE_SHIFT_16_COLORS ? 16 : 8) != 0)
        return (false);
    pixels = (const unsigned char *)(JO_VDP1_VRAM + JO_MULT_BY_8(texture->adr));
    // The texel (x, y) of the copy: the texel (y, height - 1 - x) of the texture
    if (mode == JO_VDP1_TEXTURE_SIZE_SHIFT_32K_COLORS)
    {
        img.width = (unsigned short)height;
        img.height = (unsigned short)width;
        img.data = (jo_color *)jo_malloc(width * height * sizeof(jo_color));
        if (img.data == JO_NULL)
            return (false);
        for (JO_ZERO(y); y < width; ++y)
            for (JO_ZERO(x); x < height; ++x)
                img.data[y * height + x] = ((const jo_color *)pixels)[(height - 1 - x) * width + y];
        id = jo_sprite_add(&img);
        jo_free(img.data);
    }
    else if (mode == JO_VDP1_TEXTURE_SIZE_SHIFT_256_COLORS)
    {
        data = (unsigned char *)jo_malloc(width * height);
        if (data == JO_NULL)
            return (false);
        for (JO_ZERO(y); y < width; ++y)
            for (JO_ZERO(x); x < height; ++x)
                data[y * height + x] = pixels[(height - 1 - x) * width + y];
        img8.width = (unsigned short)height;
        img8.height = (unsigned short)width;
        img8.data = data;
        id = jo_sprite_add_8bits_image(&img8);
        jo_free(data);
    }
    else if (mode == JO_VDP1_TEXTURE_SIZE_SHIFT_16_COLORS)
    {
        data = (unsigned char *)jo_malloc(JO_DIV_BY_2(width * height));
        if (data == JO_NULL)
            return (false);
        jo_memset(data, 0, JO_DIV_BY_2(width * height));
        for (JO_ZERO(y); y < width; ++y)
            for (JO_ZERO(x); x < height; ++x)
            {
                texel = pixels[JO_DIV_BY_2((height - 1 - x) * width + y)];
                texel = (y & 1) ? (texel & 0xF) : JO_DIV_BY_16(texel);
                data[JO_DIV_BY_2(y * height + x)] |= (unsigned char)((x & 1) ? texel : JO_MULT_BY_16(texel));
            }
        id = __jo_sprite_add_4bits(data, (unsigned short)height, (unsigned short)width, __jo_sprite_lut[sprite_id]);
        jo_free(data);
    }
    else
        return (false);
    if (id < 0)
        return (false);
    tiles->sprite[0] = (unsigned short)id;
    tiles->levels |= JO_3D_TILES_TURNED;
    return (true);
}

void                                        jo_3d_set_texture_grid(const int sprite_id, const int cell)
{
    jo_3d_texture_tiles                     *tiles;

    if (sprite_id < 0 || sprite_id >= JO_MAX_SPRITE || cell < 0 || cell > 0xFFFF || (cell == 0 && __jo_3d_tiles[sprite_id] == JO_NULL))
        return;
#ifdef JO_DEBUG
    if (__JO_SPRITE_IS_MISSING(sprite_id))
        return;
#endif
    // (the cells near the camera in tiles: see jo_3d_emit_grid())
    if (cell != 0)
        jo_3d_make_texture_subdivision(sprite_id);
    if ((tiles = jo_3d_tiles_for_write(sprite_id)) == JO_NULL)
        return;
    tiles->cell = (unsigned short)cell;
    __jo_3d_grid_emitter = jo_3d_emit_grid;
    jo_3d_update_texture_flags(sprite_id);
}

bool                                        jo_3d_set_texture_subdivision_near_only(const int sprite_id)
{
    if (!jo_3d_set_texture_subdivision(sprite_id))
        return (false);
    __jo_3d_tiles[sprite_id]->levels |= JO_3D_TILES_WHOLE_SORT;
    return (true);
}

/*
** Loop of the polygons of an object: the assembly loop __jo_3d_polygon_loop() tests the polygons and emits the common ones
** (all the vertices projected, no subdivision, front face, rejected back face or back face of a dual plane polygon that is not
** half transparent, sorted by their depths, a texture with its smaller copies or a color, without JO_3D_USE_LIGHT). The others
** go through __jo_3d_draw_polygon_slow() (C). The C loop is used when the CPU context needs it: front layer, forced
** sort key and tile of a part (subdivided polygons), tint, environment map, pixel count of the profiler.
*/

/** @brief Bytes of a polygon (jo_3d_polygon) and offset of its vertex indexes */
# define JO_3D_POLYGON_STRIDE               (20)
# define JO_3D_POLYGON_INDEX_OFFSET         (12)
/** @brief Bytes of the 4 vertex indexes of a polygon in the arrays of jo_3d_set_polygon_indexes() */
# define JO_3D_INDEX_STRIDE                 (8)
/** @brief The second index of a word of these arrays (the first one in the high half) */
# define JO_3D_INDEX_LOW_MASK               (0xFFFF)

/*
** The vertex indexes of the polygons apart (see jo_3d_set_polygon_indexes()): the assembly polygon loop reads only them, 8
** bytes per polygon instead of a 20 bytes polygon (its normal is read only for the light). The arrays are found by the
** address of the polygons in an open addressing table (linear probing), allocated with the first array.
*/

/** @brief Entry of the table of the vertex indexes apart */
typedef struct
{
    const jo_3d_polygon                     *polygons;      // JO_NULL: free
    unsigned int                            polygon_count;
    unsigned int                            *indexes;       // 2 words per polygon: the 4 indexes, the first one in the high half
}                                           jo_3d_index_entry;

/** @brief Entries of the table (a power of 2, from 16 to 65536; JO_3D_MAX_POLYGON_INDEXES in the makefile of the game) */
#ifndef JO_3D_MAX_POLYGON_INDEXES
# define JO_3D_MAX_POLYGON_INDEXES          (1024)
#endif
_Static_assert((JO_3D_MAX_POLYGON_INDEXES & (JO_3D_MAX_POLYGON_INDEXES - 1)) == 0, "JO_3D_MAX_POLYGON_INDEXES: a power of 2");
_Static_assert(JO_3D_MAX_POLYGON_INDEXES >= 16 && JO_3D_MAX_POLYGON_INDEXES <= 65536, "JO_3D_MAX_POLYGON_INDEXES: 16 to 65536");
/** @brief Most entries used: 3/4 of the table (the probes stay short) */
# define JO_3D_POLYGON_INDEXES_LOAD         (JO_3D_MAX_POLYGON_INDEXES - JO_DIV_BY_4(JO_3D_MAX_POLYGON_INDEXES))
/** @brief Multiplier of the hash of an address (Knuth) */
# define JO_3D_INDEX_HASH_MULTIPLIER        (2654435761u)
/** @brief Bits of the hash kept: the high bits of the product, as many as the bits of an index of the table */
#if JO_3D_MAX_POLYGON_INDEXES <= 1024
# define JO_3D_INDEX_HASH_SHIFT             (22)
#elif JO_3D_MAX_POLYGON_INDEXES <= 4096
# define JO_3D_INDEX_HASH_SHIFT             (20)
#elif JO_3D_MAX_POLYGON_INDEXES <= 16384
# define JO_3D_INDEX_HASH_SHIFT             (18)
#else
# define JO_3D_INDEX_HASH_SHIFT             (16)
#endif
_Static_assert((1 << (32 - JO_3D_INDEX_HASH_SHIFT)) >= JO_3D_MAX_POLYGON_INDEXES, "JO_3D_INDEX_HASH_SHIFT: too few bits");

static jo_3d_index_entry                    *__jo_3d_index_table = JO_NULL;
static unsigned int                         __jo_3d_index_count = 0;

static  __jo_force_inline unsigned int      jo_3d_index_slot(const jo_3d_polygon * const polygons)
{
    return (((unsigned int)polygons * JO_3D_INDEX_HASH_MULTIPLIER >> JO_3D_INDEX_HASH_SHIFT) & (JO_3D_MAX_POLYGON_INDEXES - 1));
}

/** @brief The entry of polygons
 *  @return The entry, JO_NULL: none
 */
static jo_3d_index_entry                    *jo_3d_index_entry_of(const jo_3d_polygon * const polygons)
{
    jo_3d_index_entry                       *e;
    unsigned int                            slot;

    if (__jo_3d_index_table == JO_NULL || polygons == JO_NULL)
        return (JO_NULL);
    for (slot = jo_3d_index_slot(polygons);; slot = (slot + 1) & (JO_3D_MAX_POLYGON_INDEXES - 1))
    {
        e = &__jo_3d_index_table[slot];
        if (e->polygons == polygons)
            return (e);
        if (e->polygons == JO_NULL)
            return (JO_NULL);
    }
}

/** @brief The vertex indexes apart of polygon data
 *  @return The array, JO_NULL: none (the indexes of the polygons are read)
 *  @remarks Checked with the polygon count: a mesh freed without jo_3d_free_polygon_indexes() whose address was taken by
 *           another one with other polygons
 */
static  __jo_force_inline const unsigned int *jo_3d_indexes_of(const jo_3d_polygon_data * const pdata)
{
    const jo_3d_index_entry                 *e;

    if (__jo_3d_index_count == 0)
        return (JO_NULL);
    e = jo_3d_index_entry_of(pdata->polygons);
    return (e != JO_NULL && e->polygon_count == pdata->polygon_count ? e->indexes : JO_NULL);
}

/** @brief Remove an entry: the next entries of its run move back (no tombstones, the probes stay short) */
static void                                 jo_3d_index_remove(jo_3d_index_entry * const removed)
{
    unsigned int                            hole;
    unsigned int                            slot;
    unsigned int                            home;
    jo_3d_index_entry                       *e;

    hole = (unsigned int)(removed - __jo_3d_index_table);
    for (slot = (hole + 1) & (JO_3D_MAX_POLYGON_INDEXES - 1);; slot = (slot + 1) & (JO_3D_MAX_POLYGON_INDEXES - 1))
    {
        e = &__jo_3d_index_table[slot];
        if (e->polygons == JO_NULL)
            break;
        home = jo_3d_index_slot(e->polygons);
        // (the entry stays if its home is in the cyclic range ]hole, slot])
        if (((slot - home) & (JO_3D_MAX_POLYGON_INDEXES - 1)) < ((slot - hole) & (JO_3D_MAX_POLYGON_INDEXES - 1)))
            continue;
        __jo_3d_index_table[hole] = *e;
        hole = slot;
    }
    __jo_3d_index_table[hole].polygons = JO_NULL;
    __jo_3d_index_table[hole].indexes = JO_NULL;
    JO_ZERO(__jo_3d_index_table[hole].polygon_count);
    --__jo_3d_index_count;
    __jo_vdp1_view_changed = true;
}

/** @brief Add an entry (the polygons have none)
 *  @return false if the table is full or out of memory
 */
static bool                                 jo_3d_index_add(const jo_3d_polygon * const polygons, const unsigned int polygon_count,
                                                            unsigned int * const indexes)
{
    unsigned int                            slot;

    if (__jo_3d_index_table == JO_NULL)
    {
        __jo_3d_index_table = (jo_3d_index_entry *)jo_malloc(JO_3D_MAX_POLYGON_INDEXES * sizeof(jo_3d_index_entry));
        if (__jo_3d_index_table == JO_NULL)
            return (false);
        jo_memset(__jo_3d_index_table, 0, JO_3D_MAX_POLYGON_INDEXES * sizeof(jo_3d_index_entry));
    }
    if (__jo_3d_index_count >= JO_3D_POLYGON_INDEXES_LOAD)
        return (false);
    for (slot = jo_3d_index_slot(polygons); __jo_3d_index_table[slot].polygons != JO_NULL; slot = (slot + 1) & (JO_3D_MAX_POLYGON_INDEXES - 1))
        ;
    __jo_3d_index_table[slot].polygons = polygons;
    __jo_3d_index_table[slot].polygon_count = polygon_count;
    __jo_3d_index_table[slot].indexes = indexes;
    ++__jo_3d_index_count;
    __jo_vdp1_view_changed = true;
    return (true);
}

bool                                        jo_3d_set_polygon_indexes(const jo_3d_polygon_data * const pdata)
{
    jo_3d_index_entry                       *e;
    unsigned int                            *indexes;
    unsigned int                            k;

    if (pdata == JO_NULL || pdata->polygons == JO_NULL || pdata->polygon_count == 0)
        return (false);
    e = jo_3d_index_entry_of(pdata->polygons);
    if (e != JO_NULL && e->polygon_count != pdata->polygon_count)
    {
        jo_free(e->indexes);
        jo_3d_index_remove(e);
        e = JO_NULL;
    }
    if (e != JO_NULL)
        indexes = e->indexes;
    else if ((indexes = (unsigned int *)jo_malloc(pdata->polygon_count * JO_3D_INDEX_STRIDE)) == JO_NULL)
        return (false);
    for (JO_ZERO(k); k < pdata->polygon_count; ++k)
    {
        indexes[JO_MULT_BY_2(k)] = JO_MULT_BY_65536((unsigned int)pdata->polygons[k].vertices[0]) | pdata->polygons[k].vertices[1];
        indexes[JO_MULT_BY_2(k) + 1] = JO_MULT_BY_65536((unsigned int)pdata->polygons[k].vertices[2]) | pdata->polygons[k].vertices[3];
    }
    if (e != JO_NULL)
        return (true);
    if (!jo_3d_index_add(pdata->polygons, pdata->polygon_count, indexes))
    {
        jo_free(indexes);
        return (false);
    }
    return (true);
}

void                                        jo_3d_free_polygon_indexes(const jo_3d_polygon_data * const pdata)
{
    jo_3d_index_entry                       *e;

    if (pdata == JO_NULL || (e = jo_3d_index_entry_of(pdata->polygons)) == JO_NULL)
        return;
    jo_free(e->indexes);
    jo_3d_index_remove(e);
    if (__jo_3d_index_count == 0)
    {
        jo_free(__jo_3d_index_table);
        __jo_3d_index_table = JO_NULL;
    }
}

void                                        __jo_3d_move_polygon_indexes(const jo_3d_polygon * const from, const jo_3d_polygon * const to)
{
    jo_3d_index_entry                       *e;
    unsigned int                            *indexes;
    unsigned int                            polygon_count;

    if ((e = jo_3d_index_entry_of(from)) == JO_NULL)
        return;
    indexes = e->indexes;
    polygon_count = e->polygon_count;
    jo_3d_index_remove(e);
    // (a free entry: the one just removed)
    jo_3d_index_add(to, polygon_count, indexes);
}

/** @brief State of the slow path of the polygon loop */
typedef struct
{
    jo_3d_cpu_context                       *ctx;
    jo_fixed                                near_z;
    const jo_vdp1_window                    *w;
    int                                     right;
    int                                     bottom;
    jo_3d_light_context                     *light;
    jo_3d_clip_context                      *clip;
    const jo_3d_polygon                     *polygons;      // The polygons of the object (their index in the messages)
    jo_fixed                                env_axes[2][3]; // The X and Y axes of the view in model space (environment map)
    bool                                    env_ready;
}                                           jo_3d_draw_state;

/** @brief jo_3d_polygon_loop.mirror in a reflected view: the loop reverses the sign of an area with it ((area ^ -1) - -1) */
# define JO_3D_LOOP_MIRRORED                (-1)

/** @brief jo_3d_polygon_loop.no_subdivision of an object none of whose polygons asked for it yet: the commands of the frame
 *  are read through the cache of the CPU, only for the objects with a polygon spread in depth */
# define JO_3D_SUBDIVISION_NOT_KNOWN        (2)

/** @brief jo_3d_polygon_loop.lit: the light of the object is not simple (no uniform scale, or the high resolution: the
 *  general way), simple, simple with a scale of 1 (no product by its inverse) */
# define JO_3D_LIT_GENERAL                  (-1)
# define JO_3D_LIT_SIMPLE                   (1)
# define JO_3D_LIT_UNIT_SCALE               (2)

/** @brief Parameters of __jo_3d_polygon_loop() (the offsets are used by the assembly) */
typedef struct                              jo_3d_polygon_loop_parameters
{
    jo_3d_vertex                            *vertices;      // 0: transformed vertices of the CPU
    jo_fixed                                zlimit;         // 4: depth limit of the window
    unsigned int                            count;          // 8: vertex count (the indexes are checked)
    jo_vdp1_command                         *commands;      // 12
    unsigned short                          *keys;          // 16
    unsigned int                            *used;          // 20
    unsigned int                            reserved;       // 24
    int                                     bias;           // 28: depth bias of the CPU
    unsigned int                            clip_mode;      // 32: draw mode bits of the window
    unsigned short                          *displayed;     // 36: displayed polygon count of the CPU
    jo_fixed                                *previous_z;    // 40: depth of the previous polygon of the CPU (JO_3D_SORT_PREVIOUS)
    const void                              *end;           // 44: end of the vertex indexes of the range (see index_stride)
    jo_3d_draw_state                        *state;         // 48: state of the slow path
    unsigned int                            gouraud_offset; // 52: offset to the tinted copy of the gouraud tables (a tint, 0: none)
    unsigned int                            no_subdivision; // 56: JO_3D_SUBDIVISION_NOT_KNOWN until a polygon of the object asks
                                                            // (__jo_3d_loop_subdivision_budget()), then 1 if the budget is spent (see
                                                            // __jo_3d_subdivision_budget_more): the polygons are not cut, fast path
    unsigned int                            pre_clipping;   // 60: JO_VDP1_PRE_CLIPPING_DISABLE for the polygons inside of the
                                                            // screen (no JO_3D_CODE_SCREEN), 0: never (see jo_3d_pre_clipping())
    short                                   window_left;    // 64: the rectangle of a clipped window (clip_mode != 0) in the
    short                                   window_right;   // 66: local coordinates of the window: a polygon out of it is
    short                                   window_top;     // 68: not drawn (see jo_3d_is_outside_window())
    short                                   window_bottom;  // 70
    unsigned int                            index_stride;   // 72: bytes from the vertex indexes of a polygon to the next ones
                                                            // (JO_3D_POLYGON_STRIDE in the polygons, JO_3D_INDEX_STRIDE in the
                                                            // array of jo_3d_set_polygon_indexes())
    const jo_3d_polygon                     *polygons;      // The first polygon of the range and its attribute: the slow path
    const jo_3d_polygon_attribute           *attributes;    // and the light find the polygon of an attribute (see
                                                            // jo_3d_loop_polygon())
    jo_3d_light_context                     *light;         // 84: the light of the object (the lit polygons of the fast path of
                                                            // the loop, as jo_3d_apply_light(); the others: __jo_3d_light_command())
    int                                     palette_light_levels; // 88: see jo_3d_set_palette_light()
    int                                     palette_light_stride; // 92
    const unsigned char                     *light_clamp;   // 96: jo_3d_light_clamp
    unsigned int                            hires;          // 100: __jo_screen.hires (no gouraud for the lit textures)
    int                                     mirror;         // 104: JO_3D_LOOP_MIRRORED in a reflected view (the front faces are
                                                            // counterclockwise, see jo_3d_set_mirror()), 0 otherwise
    int                                     lit;            // 108: the light of the object for the fast path of its lit textures:
                                                            // 0 not asked yet (__jo_3d_loop_lit()), JO_3D_LIT_xxx
#ifdef JO_COMPILE_WITH_3D_CEL_SHADING_SUPPORT
    const unsigned char                     *light_bands;   // 112: the level of each level (see jo_3d_set_light_bands())
#endif
}                                           jo_3d_polygon_loop;
#ifdef JO_PC
// (the offsets of these structures: only for the assembly)
#else
_Static_assert(__builtin_offsetof(jo_3d_polygon_loop, gouraud_offset) == 52, "__jo_3d_polygon_loop: offset of gouraud_offset");
_Static_assert(__builtin_offsetof(jo_3d_cpu_context, previous_attribute) - __builtin_offsetof(jo_3d_cpu_context, previous_polygon_z) == 76,
               "__jo_3d_polygon_loop: offset of previous_attribute");
_Static_assert(__builtin_offsetof(jo_3d_polygon_loop, lit) == 108 && JO_3D_LIT_UNIT_SCALE == 2 && JO_3D_LIT_SIMPLE > 0 &&
               JO_3D_LIT_GENERAL < 0 && JO_3D_POLYGON_STRIDE == 20 && __builtin_offsetof(jo_3d_polygon, vertices) == 12,
               "__jo_3d_polygon_loop: the light of the object, the normal before the vertex indexes");
_Static_assert(__builtin_offsetof(jo_3d_polygon_loop, no_subdivision) == 56 && JO_3D_SUBDIVISION_NOT_KNOWN == 2,
               "__jo_3d_polygon_loop: offset of no_subdivision");
_Static_assert(__builtin_offsetof(jo_3d_polygon_loop, window_left) == 64 && __builtin_offsetof(jo_3d_polygon_loop, window_bottom) == 70,
               "__jo_3d_polygon_loop: offset of the window");
_Static_assert(__builtin_offsetof(jo_3d_polygon_loop, pre_clipping) == 60, "__jo_3d_polygon_loop: offset of pre_clipping");
_Static_assert(__builtin_offsetof(jo_3d_polygon_loop, index_stride) == 72, "__jo_3d_polygon_loop: offset of index_stride");
_Static_assert(__builtin_offsetof(jo_3d_polygon_loop, attributes) == 80 && __builtin_offsetof(jo_3d_polygon_loop, light) == 84 &&
               __builtin_offsetof(jo_3d_polygon_loop, palette_light_levels) == 88 &&
               __builtin_offsetof(jo_3d_polygon_loop, palette_light_stride) == 92 &&
               __builtin_offsetof(jo_3d_polygon_loop, light_clamp) == 96 && __builtin_offsetof(jo_3d_polygon_loop, hires) == 100,
               "__jo_3d_polygon_loop: offsets of the light");
_Static_assert(__builtin_offsetof(jo_3d_polygon_loop, mirror) == 104, "__jo_3d_polygon_loop: offset of mirror");
#ifdef JO_COMPILE_WITH_3D_CEL_SHADING_SUPPORT
_Static_assert(__builtin_offsetof(jo_3d_polygon_loop, light_bands) == 112, "__jo_3d_polygon_loop: offset of light_bands");
#endif
/* The light in the assembly loop (label 42, as jo_3d_apply_light()): the layout of its context, the values it tests */
_Static_assert(__builtin_offsetof(jo_3d_light_context, ready) == 0 && __builtin_offsetof(jo_3d_light_context, uniform_scale) == 1 &&
               sizeof(bool) == 1 && __builtin_offsetof(jo_3d_light_context, light) == 4 &&
               __builtin_offsetof(jo_3d_light_context, inverse_scale) == 16, "__jo_3d_polygon_loop: the light context");
#endif
_Static_assert(JO_3D_USE_LIGHT == 8 && JO_3D_USE_PALETTE == 32 && JO_3D_USE_TEXTURE == 4 && JO_3D_LIGHT_IN_DETAIL == 64 &&
               JO_3D_UNIT_NORMAL == 128, "__jo_3d_polygon_loop: the sort flags");
_Static_assert(JO_VDP1_COLOR_MODE_MASK == 0x38 && JO_VDP1_COLOR_MODE_RGB == 0x28 && JO_VDP1_COLOR_MODE_16_LOOKUP == 0x08 &&
               JO_VDP1_COLOR_MODE_16_BANK == 0 && JO_COLOR_SATURN_MSB == 0x8000 && JO_VDP1_COLOR_CALC_MASK == 7 &&
               JO_VDP1_COLOR_CALC_GOURAUD == 4 && JO_DIV_BY_8(JO_VDP1_LIGHT_TABLE_OFFSET) == 0xFFE0 &&
               JO_3D_LIGHT_NEUTRAL_LEVEL == 16 && JO_3D_RGB_COMPONENT_MASK == 31, "__jo_3d_polygon_loop: the values of the light");
_Static_assert(sizeof(jo_3d_polygon) == JO_3D_POLYGON_STRIDE && __builtin_offsetof(jo_3d_polygon, vertices) == JO_3D_POLYGON_INDEX_OFFSET &&
               sizeof(jo_3d_polygon_attribute) == 12, "__jo_3d_polygon_loop: the polygons and their attributes");
_Static_assert(sizeof(jo_texture_definition) == 8 && __builtin_offsetof(jo_texture_definition, adr) == 4 &&
               __builtin_offsetof(jo_texture_definition, size) == 6, "__jo_3d_polygon_loop: packed texture address and size");

/** @brief Check if a polygon (its 4 vertices projected) is outside of the rectangle of a window
 *  @param v The 4 vertices
 *  @param w The window
 *  @return true if all the vertices are on the same side out of the rectangle
 */
static  __jo_force_inline bool              jo_3d_is_outside_window(jo_3d_vertex * const v[4], const jo_vdp1_window * const w)
{
    int                                     x[4];
    int                                     y[4];
    register int                            i;

    for (JO_ZERO(i); i < 4; ++i)
    {
        x[i] = JO_3D_VERTEX_X(v[i]);
        y[i] = JO_3D_VERTEX_Y(v[i]);
    }
    // (the vertices are relative to the local coordinates of the window)
    return (JO_MAX(JO_MAX(x[0], x[1]), JO_MAX(x[2], x[3])) < w->left - w->origin_x ||
            JO_MIN(JO_MIN(x[0], x[1]), JO_MIN(x[2], x[3])) > w->right - w->origin_x ||
            JO_MAX(JO_MAX(y[0], y[1]), JO_MAX(y[2], y[3])) < w->top - w->origin_y ||
            JO_MIN(JO_MIN(y[0], y[1]), JO_MIN(y[2], y[3])) > w->bottom - w->origin_y);
}

/** @brief The polygons of a window drawn with the pre-clipping of the VDP1 disabled when they are inside of the screen (their 4
 *  vertices: the VDP1 tests each line against the clipping area before it draws it, about 4 cycles per line for nothing;
 *  measured in Mednafen: 7 % of the drawing time of the fighters demo)
 *  @param w Window
 *  @return JO_VDP1_PRE_CLIPPING_DISABLE, or 0: a clipped window that is not a screen of its own (the pre-clipping of the
 *  VDP1 skips the lines of a polygon out of its rectangle: kept)
 *  @remarks The image doesn't change: the pixels out of the clipping area are not drawn anyway
 *  @remarks The assembly loop (the outcodes of the vertices, against the screen of the window); the C code tests the screen
 *  positions against the system clipping area, in the windows without clipping (see jo_3d_emit_polygon())
 */
static  __jo_force_inline unsigned int      jo_3d_pre_clipping(const jo_vdp1_window * const w)
{
    return (w->clip_mode != 0 && !w->screen ? 0 : JO_VDP1_PRE_CLIPPING_DISABLE);
}

#ifdef JO_TEST_PATH_COUNTS
/** @brief Test (JO_TEST_PATH_COUNTS, read by the game and printed with the profile): the polygons through the general path,
 *  by CPU (0: master, 4: slave) and reason (0: none, drawn as one polygon by the C code, 1: drawn in parts, 2: clipped,
 *  3: the commands of the parts); [1][0] and [5][0]: the polygons of the C loop (a mirror, a tint, an environment map...).
 *  All the textured polygons with tiles beyond their subdivision depth were in [.][0] (the assembly loop sent them to the
 *  slow path by mistake): 260 per frame, about 3 ms on each CPU */
volatile unsigned int                       __jo_3d_path_counts[8][4];
volatile unsigned int                       __jo_3d_path_reasons[8];
#endif

#ifndef JO_TEST_NO_SLIVER
/** @brief Check if a textured polygon is seen as a thin line (see jo_3d_emit_sliver())
 *  @param v The 4 vertices (projected, inside of the guard band)
 *  @param cross Cross product of the diagonals of its screen positions (the area x 2, front face: positive)
 *  @return true if its extent is at least JO_3D_SLIVER_EXTENT and its mean width under JO_3D_SLIVER_WIDTH
 *  @remarks The assembly loop sends such polygons to jo_3d_draw_polygon_general() (see __jo_3d_polygon_loop(), the label
 *  13; it leaves out the thin lines up and down the screen): the extent is the longest diagonal (the chebyshev length)
 */
static  __jo_force_inline bool              jo_3d_is_sliver(jo_3d_vertex * const v[4], const int cross)
{
    int                                     extent;

    extent = JO_MAX(JO_MAX(JO_ABS(JO_3D_VERTEX_X(v[2]) - JO_3D_VERTEX_X(v[0])), JO_ABS(JO_3D_VERTEX_Y(v[2]) - JO_3D_VERTEX_Y(v[0]))),
                    JO_MAX(JO_ABS(JO_3D_VERTEX_X(v[3]) - JO_3D_VERTEX_X(v[1])), JO_ABS(JO_3D_VERTEX_Y(v[3]) - JO_3D_VERTEX_Y(v[1]))));
    return (extent >= JO_3D_SLIVER_EXTENT && cross < JO_MULT_BY_2(JO_3D_SLIVER_WIDTH) * extent);
}

/** @brief The color of a textured polygon drawn as a thin line (see jo_3d_emit_sliver()): the mean color of its
 *  texture, with the light of its copy of the color lookup table (jo_3d_set_uniform_gouraud_skipped(): the light is in the
 *  copy). A polygon lit again by point lights (jo_3d_point_lights_add_mesh()) has a gouraud table over its copy: the copy
 *  counts too (without it, the night baked in the copy of a ground was lost: a pale band in the headlights)
 *  @param a Attribute of the polygon
 *  @param mean Mean color of its texture
 *  @return The color
 */
static unsigned short                       jo_3d_lit_lut_color(const jo_3d_polygon_attribute * const a, const unsigned int mean)
{
    const volatile unsigned short           *lut;
    const volatile unsigned short           *copy;
    unsigned int                            color;
    unsigned int                            result;
    unsigned int                            unit;
    unsigned int                            mask;
    int                                     from;
    int                                     to;
    int                                     i;

    color = mean;
    if ((a->draw_mode & JO_VDP1_COLOR_MODE_MASK) != JO_VDP1_COLOR_MODE_16_LOOKUP ||
        __jo_sprite_lut[a->texture_id] == 0 || a->color == __jo_sprite_lut[a->texture_id])
        return ((unsigned short)color);
    lut = (const volatile unsigned short *)(JO_VDP1_VRAM + JO_MULT_BY_8(__jo_sprite_lut[a->texture_id]));
    copy = (const volatile unsigned short *)(JO_VDP1_VRAM + JO_MULT_BY_8(a->color));
    // (the light of each component: the difference of an RGB color of the table and of its copy, a copy not saturated
    // (between 1 and 30); the mean color with it, between 0 and 31 as the VDP1. Each component in place, times its unit:
    // a shift by a variable is a call to a routine of the compiler on the SH-2)
    result = JO_COLOR_SATURN_MSB;
    for (unit = 1; unit <= 1024; unit = JO_MULT_BY_32(unit))
    {
        mask = JO_MULT_BY_32(unit) - unit;
        to = (int)(color & mask);
        for (i = 1; i < 16; ++i)
        {
            if (!(lut[i] & JO_COLOR_SATURN_MSB))
                continue;
            from = (int)(copy[i] & mask);
            if (from < (int)unit || from > (int)(mask - unit))
                continue;
            to += from - (int)(lut[i] & mask);
            break;
        }
        result |= (unsigned int)JO_MIN((int)mask, JO_MAX(0, to));
    }
    return ((unsigned short)result);
}

/** @brief The color of a textured polygon drawn as a thin line: the mean color of its texture (see jo_3d_lit_lut_color())
 *  @param a Attribute of the polygon
 *  @return The color
 */
static unsigned short                       jo_3d_sliver_color(const jo_3d_polygon_attribute * const a)
{
    return (jo_3d_lit_lut_color(a, __jo_sprite_mean_color[a->texture_id]));
}

/** @brief Draw a textured polygon seen as a thin line (see JO_3D_SLIVER_EXTENT) as a polygon of the mean color of its
 *  texture: the strip along the line that holds its 4 corners, the VDP1 draws it in a few lines as long as the strip
 *  (the textured polygon cost about the square of its length)
 *  @param k Parameters of the loop
 *  @param v The 4 vertices (projected, inside of the guard band)
 *  @param p Polygon
 *  @param a Its attribute (its gouraud table is kept: the light)
 *  @return false if the command table is full
 */
static bool                                 jo_3d_emit_sliver(const jo_3d_polygon_loop * const k, jo_3d_vertex * const v[4],
                                                              const jo_3d_polygon * const p, const jo_3d_polygon_attribute * const a)
{
    jo_3d_draw_state                        *s;
    jo_3d_vertex                            strip[4];
    int                                     along[4];
    int                                     across[4];
    int                                     first;
    int                                     last;
    int                                     offset;
    int                                     low;
    int                                     high;
    int                                     i;
    bool                                    vertical;
    bool                                    result;

    s = k->state;
    // The line: along the X axis of the screen, or the Y axis when the polygon is taller than wide
    vertical = JO_MAX(JO_ABS(JO_3D_VERTEX_Y(v[2]) - JO_3D_VERTEX_Y(v[0])), JO_ABS(JO_3D_VERTEX_Y(v[3]) - JO_3D_VERTEX_Y(v[1]))) >
               JO_MAX(JO_ABS(JO_3D_VERTEX_X(v[2]) - JO_3D_VERTEX_X(v[0])), JO_ABS(JO_3D_VERTEX_X(v[3]) - JO_3D_VERTEX_X(v[1])));
    for (JO_ZERO(i); i < 4; ++i)
    {
        along[i] = vertical ? JO_3D_VERTEX_Y(v[i]) : JO_3D_VERTEX_X(v[i]);
        across[i] = vertical ? JO_3D_VERTEX_X(v[i]) : JO_3D_VERTEX_Y(v[i]);
    }
    // Its ends: the first and the last corners along the axis
    JO_ZERO(first);
    JO_ZERO(last);
    for (i = 1; i < 4; ++i)
    {
        if (along[i] < along[first])
            first = i;
        if (along[i] > along[last])
            last = i;
    }
    // The 2 other corners: their distances across the line from one end to the other, the strip holds them (the Q16
    // ratio: the corners are at most 2 x the guard band apart, the division is exact enough)
    JO_ZERO(low);
    JO_ZERO(high);
    for (JO_ZERO(i); i < 4; ++i)
    {
        if (i == first || i == last)
            continue;
        offset = across[i] - across[first] -
                 jo_fixed2int(jo_fixed_mult(jo_int2fixed(across[last] - across[first]),
                                            jo_fixed_div(jo_int2fixed(along[i] - along[first]), jo_int2fixed(along[last] - along[first]))));
        low = JO_MIN(low, offset);
        high = JO_MAX(high, offset);
    }
    // (not a line: a quad folded on the screen, see JO_3D_SLIVER_MAX_WIDTH)
    if (high - low > JO_3D_SLIVER_MAX_WIDTH)
        return (jo_3d_emit_polygon_call(s->ctx, v[0], v[1], v[2], v[3], JO_NULL, p, a, k->commands, k->keys, k->reserved, k->used,
                                        s->light));
    // The strip, clockwise on the screen (a front face): from A-D (its start) to B-C (its end), the VDP1 draws it in
    // high - low + 1 lines
    if (vertical)
    {
        jo_3d_set_vertex(&strip[0], across[first] + high, along[first], v[first]->zc, 0);
        jo_3d_set_vertex(&strip[1], across[last] + high, along[last], v[last]->zc, 0);
        jo_3d_set_vertex(&strip[2], across[last] + low, along[last], v[last]->zc, 0);
        jo_3d_set_vertex(&strip[3], across[first] + low, along[first], v[first]->zc, 0);
    }
    else
    {
        jo_3d_set_vertex(&strip[0], along[first], across[first] + low, v[first]->zc, 0);
        jo_3d_set_vertex(&strip[1], along[last], across[last] + low, v[last]->zc, 0);
        jo_3d_set_vertex(&strip[2], along[last], across[last] + high, v[last]->zc, 0);
        jo_3d_set_vertex(&strip[3], along[first], across[first] + high, v[first]->zc, 0);
    }
    // (the sort key of the polygon itself: its 4 depths, see jo_3d_emit_polygon(); the strip has the depths of its ends
    // twice)
    s->ctx->sliver_color = jo_3d_sliver_color(a);
    result = jo_3d_emit_polygon_call(s->ctx, &strip[0], &strip[1], &strip[2], &strip[3], JO_NULL, p, a, k->commands, k->keys,
                                     k->reserved, k->used, s->light);
    s->ctx->sliver_color = 0;
    return (result);
}
#endif

/** @brief Draw one polygon: the general case (see __jo_3d_polygon_loop())
 *  @param k Parameters of the loop
 *  @param p Polygon
 *  @param a Its attribute
 *  @return false if the command table is full (or an index is invalid)
 *  @remarks Called by the assembly loop: not static (not inlined, kept by the link time optimization)
 */
/** @brief The level of the parts of a polygon lit in detail by the point lights (a lamp near a big wall: the light of its
 *  grid at the corners of its parts, see __jo_3d_light_details), when it is big on the screen: ctx->light_detail set to its
 *  grid. With its texture in tiles: JO_3D_LIGHT_DETAIL x JO_3D_LIGHT_DETAIL parts (2 x 2 when it is smaller on the screen, when
 *  its light needs no more (see JO_3D_LIGHT_DETAIL_PARTS) or with one level of tiles); its tiles asked for else. The other ways to draw it take the light of the grid where they cut
 *  it (a texture that repeats, the near plane). A polygon without texture or a triangle: as before (the light of its corners)
 *  @param ctx Context of the CPU
 *  @param v Its vertices
 *  @param any Their codes
 *  @param polygons The polygons of the object
 *  @param index Its index in them
 *  @param a Its attribute
 *  @param used The commands of the CPU (the budget of the subdivisions, see __jo_3d_subdivision_budget_more)
 *  @param level Its level (see jo_3d_subdivision_level())
 *  @return Its level
 */
static int                                  jo_3d_light_detail_level(jo_3d_cpu_context * const ctx, jo_3d_vertex * const v[4], const unsigned int any,
                                                                     const jo_3d_polygon * const polygons, const unsigned int index,
                                                                     const jo_3d_polygon_attribute * const a, const unsigned int used,
                                                                     const int level)
{
    const jo_3d_texture_tiles               *tiles;
    int                                     parts;
    int                                     x0;
    int                                     x1;
    int                                     y0;
    int                                     y1;
    int                                     k;

    if (!(a->sort & JO_3D_USE_TEXTURE) || v[3] == v[2] || !(a->draw_mode & JO_VDP1_COLOR_CALC_GOURAUD) || __jo_3d_light_details == JO_NULL)
        return (level);
    // (the grids of the object: read again when it is another one or when the lights gave others)
    if (ctx->light_detail_mesh != polygons || ctx->light_detail_generation != __jo_3d_light_detail_generation)
    {
        ctx->light_detail_mesh = polygons;
        ctx->light_detail_generation = __jo_3d_light_detail_generation;
        ctx->light_detail_of = __jo_3d_light_details(polygons);
    }
    if (ctx->light_detail_of == JO_NULL || ctx->light_detail_of[index] == JO_3D_LIGHT_NO_DETAIL)
        return (level);
    parts = JO_3D_LIGHT_DETAIL;
    if (!(any & (JO_3D_CODE_NEAR | JO_3D_CODE_VIEW)))
    {
        x0 = x1 = JO_3D_VERTEX_X(v[0]);
        y0 = y1 = JO_3D_VERTEX_Y(v[0]);
        for (k = 1; k < 4; ++k)
        {
            x0 = JO_MIN(x0, JO_3D_VERTEX_X(v[k]));
            x1 = JO_MAX(x1, JO_3D_VERTEX_X(v[k]));
            y0 = JO_MIN(y0, JO_3D_VERTEX_Y(v[k]));
            y1 = JO_MAX(y1, JO_3D_VERTEX_Y(v[k]));
        }
        k = JO_MAX(x1 - x0, y1 - y0);
        if (k < JO_3D_LIGHT_DETAIL_PIXELS)
            return (level);
        // (2 x 2 parts up to 4 times that: as good for the light, a quarter of the parts)
        if (k < JO_MULT_BY_4(JO_3D_LIGHT_DETAIL_PIXELS))
            parts = JO_DIV_BY_2(JO_3D_LIGHT_DETAIL);
    }
    // (the parts its light needs, see __jo_3d_light_detail_grid)
    ctx->light_detail = __jo_3d_light_detail_grid(ctx->light_detail_of[index], parts);
    if (parts > JO_DIV_BY_2(JO_3D_LIGHT_DETAIL))
        parts = JO_MIN(parts, (int)ctx->light_detail[JO_3D_LIGHT_DETAIL_PARTS]);
    // (the frame nearly full: not cut more, the light of the grid where it is cut)
    if (jo_3d_subdivision_spent(ctx, used, v))
        return (level);
    tiles = __jo_3d_tiles[a->texture_id];
    // (a texture that repeats: its grid takes the light of the grid, see jo_3d_emit_grid())
    if (tiles != JO_NULL && tiles->cell != 0)
        return (level);
    // (drawn as one without it, all on the screen: its parts cut on the screen, see jo_3d_light_parts_row())
    ctx->light_parts = level == 0 && !(any & (JO_3D_CODE_SCREEN | JO_3D_CODE_GUARD | JO_3D_CODE_NEAR | JO_3D_CODE_VIEW));
    // (drawn as one without it: its parts sorted as the polygon, with one depth. Each one with its own depth, a wall cut for
    // its light was drawn over the ceiling that hides its top, part by part, as the light changed)
    ctx->light_whole = level == 0;
    if (tiles != JO_NULL && JO_3D_TILE_LEVEL_COUNT(tiles) >= 2)
        return (JO_MAX(level, parts));
    if (tiles != JO_NULL && JO_3D_TILE_LEVEL_COUNT(tiles) == 1)
        return (JO_MAX(level, JO_DIV_BY_2(JO_3D_LIGHT_DETAIL)));
    ctx->light_parts = false;
    ctx->light_whole = false;
    if (tiles == JO_NULL || !(tiles->levels & JO_3D_TILES_NO_CACHE))
        jo_3d_want_tiles(a->texture_id, JO_3D_TILE_WANTED);
    return (level);
}

/** @brief Check if a polygon through the near plane faces away, from the view space positions of its vertices (the screen
 *  positions of the vertices behind the camera can't tell it)
 *  @return true if it faces away (see jo_3d_view_back_face())
 */
static bool                                 jo_3d_near_back_face(const jo_3d_draw_state * const s, jo_3d_vertex * const v[4])
{
    jo_fixed                                view[4][3];
    int                                     i;

    jo_3d_ready_clip_context(s->ctx, s->w, s->right, s->bottom, s->clip);
    for (JO_ZERO(i); i < 4; ++i)
        jo_3d_vertex_view(s->ctx, v[i], s->w, s->clip->inverse_pd, view[i]);
    return (jo_3d_view_back_face(s->ctx, (const jo_fixed (*)[3])view));
}

static bool                                 jo_3d_draw_polygon_general(const jo_3d_polygon_loop * const k, const jo_3d_polygon * const p,
                                                                       const jo_3d_polygon_attribute * const a)
{
    jo_3d_draw_state                        *s;
    jo_3d_cpu_context                       *ctx;
    jo_3d_vertex                            *v[4];
    unsigned int                            all;
    unsigned int                            any;
    int                                     level;
    int                                     guard;
    bool                                    result;

    s = k->state;
    ctx = s->ctx;
    if (p->vertices[0] >= k->count || p->vertices[1] >= k->count || p->vertices[2] >= k->count || p->vertices[3] >= k->count)
    {
#ifdef JO_DEBUG
        if (!ctx->slave)
            jo_core_error("Polygon %d: invalid vertex index %d %d %d %d (vertex count=%d)", (int)(p - s->polygons), p->vertices[0],
                          p->vertices[1], p->vertices[2], p->vertices[3], k->count);
#endif
        return (false);
    }
    v[0] = &k->vertices[p->vertices[0]];
    v[1] = &k->vertices[p->vertices[1]];
    v[2] = &k->vertices[p->vertices[2]];
    v[3] = &k->vertices[p->vertices[3]];
    // (the outcodes are in the low bits of the depths: they don't matter in the comparison)
    all = (unsigned int)(v[0]->zc & v[1]->zc & v[2]->zc & v[3]->zc);
    // Outside of the screen, all behind the near plane, or too far
    if ((all & (JO_3D_CODE_SCREEN | JO_3D_CODE_NEAR)) ||
        JO_MIN(JO_MIN(v[0]->zc, v[1]->zc), JO_MIN(v[2]->zc, v[3]->zc)) > k->zlimit)
        return (true);
    any = (unsigned int)(v[0]->zc | v[1]->zc | v[2]->zc | v[3]->zc) & JO_3D_CODE_MASK;
    // Clipped to the rectangle of the window (a mirror): outside of it, not drawn (the VDP1 would go through all its pixels)
    if (k->clip_mode != 0 && !(any & (JO_3D_CODE_NEAR | JO_3D_CODE_VIEW)) && jo_3d_is_outside_window(v, s->w))
        return (true);
    // A front face only, through the near plane or beyond the guard band: its facing from the view space (the assembly loop
    // tests only the polygons on the screen). Clipped without it, the back of a polygon under the camera (the bottom of a
    // road, of a floor) was drawn over the picture
    if ((any & (JO_3D_CODE_NEAR | JO_3D_CODE_GUARD | JO_3D_CODE_VIEW)) && a->plane == JO_3D_SINGLE_PLANE && jo_3d_near_back_face(s, v))
        return (true);
    if ((any & JO_3D_CODE_GUARD) && (a->sort & JO_3D_USE_TEXTURE))
    {
        guard = jo_3d_texture_guard_band(ctx);
        any = (any & ~(unsigned int)JO_3D_CODE_GUARD) |
              ((jo_3d_texture_code(v[0], s->right, s->bottom, guard) | jo_3d_texture_code(v[1], s->right, s->bottom, guard) |
                jo_3d_texture_code(v[2], s->right, s->bottom, guard) | jo_3d_texture_code(v[3], s->right, s->bottom, guard)) &
               JO_3D_CODE_GUARD);
    }
    // Near the camera: drawn in parts (see jo_3d_set_texture_subdivision())
    level = jo_3d_subdivision_level(ctx, *k->used, v, any, a);
    // (lit in detail by the point lights, see jo_3d_light_detail_level())
    if (a->sort & JO_3D_LIGHT_IN_DETAIL)
        level = jo_3d_light_detail_level(ctx, v, any, s->polygons, (unsigned int)(p - s->polygons), a, *k->used, level);
#ifdef JO_TEST_PATH_COUNTS
    ++__jo_3d_path_counts[ctx->slave ? 4 : 0][level > 0 ? 1 : ((any & (JO_3D_CODE_NEAR | JO_3D_CODE_GUARD)) ? 2 : 0)];
    // (the polygons drawn as one by the general path, by the test of jo_3d_subdivision_level() that said no, master CPU)
    if (!ctx->slave && level == 0 && !(any & (JO_3D_CODE_NEAR | JO_3D_CODE_GUARD)))
        ++__jo_3d_path_reasons[__jo_3d_sub_reason & 7];
#endif
    if (level < 0)
    {
        jo_profile_begin(JO_PROFILE_3D_CLIP);
        result = jo_3d_emit_banded_polygon(ctx, v, -level, s->near_z, s->w, s->right, s->bottom, p, a, k->commands, k->keys, k->reserved,
                                           k->used, s->light, s->clip);
        jo_profile_end(JO_PROFILE_3D_CLIP);
        return (result);
    }
    if (level > 0)
    {
        jo_profile_begin(JO_PROFILE_3D_CLIP);
#ifdef JO_TEST_PATH_COUNTS
        __jo_3d_path_counts[ctx->slave ? 4 : 0][3] -= *k->used;
#endif
        result = jo_3d_emit_subdivided_polygon(ctx, v, level, s->near_z, s->w, s->right, s->bottom, p, a, k->commands, k->keys, k->reserved,
                                               k->used, s->light, s->clip);
#ifdef JO_TEST_PATH_COUNTS
        __jo_3d_path_counts[ctx->slave ? 4 : 0][3] += *k->used;
#endif
        jo_profile_end(JO_PROFILE_3D_CLIP);
        return (result);
    }
    if (!(any & (JO_3D_CODE_NEAR | JO_3D_CODE_GUARD)))
    {
        // Seen as a thin line: a polygon of the mean color of its texture (see jo_3d_emit_sliver())
        // (JO_TEST_NO_SLIVER: drawn as they are, to compare on the console; JO_3D_CROP_EXTENT=9999: no cut of the parts)
#ifndef JO_TEST_NO_SLIVER
        if ((a->sort & JO_3D_USE_TEXTURE) && __jo_sprite_mean_color[a->texture_id] != 0 && !ctx->mirror && a->plane == JO_3D_SINGLE_PLANE)
        {
            int                             cross;

            cross = (JO_3D_VERTEX_X(v[2]) - JO_3D_VERTEX_X(v[0])) * (JO_3D_VERTEX_Y(v[3]) - JO_3D_VERTEX_Y(v[1])) -
                    (JO_3D_VERTEX_X(v[3]) - JO_3D_VERTEX_X(v[1])) * (JO_3D_VERTEX_Y(v[2]) - JO_3D_VERTEX_Y(v[0]));
            if (cross >= 0 && jo_3d_is_sliver(v, cross))
                return (jo_3d_emit_sliver(k, v, p, a));
        }
#endif
        return (jo_3d_emit_polygon_call(ctx, v[0], v[1], v[2], v[3], JO_NULL, p, a, k->commands, k->keys, k->reserved, k->used, s->light));
    }
    // Crossing the near plane or far outside of the screen: clipped
    jo_profile_begin(JO_PROFILE_3D_CLIP);
    result = jo_3d_emit_clipped_polygon(ctx, v, JO_NULL, any, s->near_z, s->w, s->right, s->bottom, p, a, JO_NULL, k->commands, k->keys,
                                        k->reserved, k->used, s->light, s->clip);
    jo_profile_end(JO_PROFILE_3D_CLIP);
    return (result);
}

/** @brief The axes of the reflection of an object (once per object): right and down across the direction from the camera
 *  to the object (the view seen from the camera when the object is straight ahead: the reflection changes when it moves on
 *  the screen), in model space (normalized: the scale of the object). Kept in the map for its live reflection (master CPU)
 *  @param s State of the loop
 *  @param e Environment map of the object
 */
static void                                 jo_3d_environment_axes(jo_3d_draw_state * const s, jo_3d_environment * const e)
{
    jo_fixed                                (*m)[3];
    jo_vector_fixed                         basis[3];
    jo_fixed                                distance;
    jo_fixed                                length;
    int                                     k;
    int                                     i;

    m = s->ctx->matrix;
    basis[2].x = m[3][0];
    basis[2].y = m[3][1];
    basis[2].z = m[3][2];
    distance = jo_vector_fixed_length(&basis[2]);
    if (distance > 0)
        jo_vector_fixed_normalize(&basis[2], &basis[2]);
    else
    {
        JO_ZERO(basis[2].x);
        JO_ZERO(basis[2].y);
        basis[2].z = JO_FIXED_1;
    }
    // (right: across the direction in the horizontal plane of the view; down: direction x right)
    basis[0].x = basis[2].z;
    JO_ZERO(basis[0].y);
    basis[0].z = -basis[2].x;
    if ((JO_ABS(basis[0].x) | JO_ABS(basis[0].z)) == 0)
        basis[0].x = JO_FIXED_1;
    jo_vector_fixed_normalize(&basis[0], &basis[0]);
    jo_vector_fixed_cross(&basis[2], &basis[0], &basis[1]);
    for (JO_ZERO(k); k < 2; ++k)
    {
        for (JO_ZERO(i); i < 3; ++i)
            s->env_axes[k][i] = jo_fixed_dot(m[i], (const jo_fixed *)&basis[k]);
        length = jo_fixed_sqrt(jo_3d_squared_length((const jo_pos3D_fixed *)s->env_axes[k]));
        if (length > 0)
            for (JO_ZERO(i); i < 3; ++i)
                s->env_axes[k][i] = jo_fixed_div(s->env_axes[k][i], length);
    }
    s->env_ready = true;
    if (e->mirror_width != 0)
        e->mirror_near = distance > JO_FIXED_1 ? jo_fixed_div(JO_INT_TO_FIXED(JO_3D_MIRROR_NEAR), distance) : 0;
    if (e->point_normals != JO_NULL)
        jo_memset(e->point_colors, 0, e->point_count * sizeof(*e->point_colors));
    if (!s->ctx->slave)
    {
        for (JO_ZERO(k); k < 3; ++k)
        {
            e->basis[k][0] = basis[k].x;
            e->basis[k][1] = basis[k].y;
            e->basis[k][2] = basis[k].z;
        }
        e->distance = distance;
    }
}

/** @brief The tile of the environment map of a polygon (the words of the texture of the command, see jo_3d_emit_polygon()) */
static unsigned int                         jo_3d_environment_tile(jo_3d_draw_state * const s, const jo_3d_polygon * const p)
{
    jo_3d_environment                       *e;
    jo_fixed                                u;
    jo_fixed                                v;
    int                                     i;
    int                                     j;

    e = &__jo_3d_environments[s->ctx->environment];
    // (no tile: not an environment map. A program without them: the compiler saw a division by 0 in this function and called
    // abort() there, it linked the signals of the C library and their data, about 2.5 KB)
    if (e->tiles <= 0)
        return (0);
    if (!s->env_ready)
        jo_3d_environment_axes(s, e);
    // The normal across the direction of the object: -1 to 1 to the right and down: the tile (i, j)
    u = jo_fixed_dot((const jo_fixed *)&p->normal, s->env_axes[0]);
    v = jo_fixed_dot((const jo_fixed *)&p->normal, s->env_axes[1]);
    i = (int)(((long long)(u + JO_FIXED_1) * e->tiles) >> 17);
    j = (int)(((long long)(v + JO_FIXED_1) * e->tiles) >> 17);
    i = JO_MIN(JO_MAX(i, 0), e->tiles - 1);
    j = JO_MIN(JO_MAX(j, 0), e->tiles - 1);
    // (the step and the size of a tile: computed once, a division per polygon was 6 % of the time of the CPU in the
    // environment mapping demo)
    return (((__jo_sprite_def[e->sprite].adr + (unsigned int)(j * e->tiles + i) * e->tile_step) << 16) | e->tile_size);
}

void                                        jo_3d_mesh_normals_changed(jo_3d_mesh * const mesh)
{
    unsigned int                            k;

    for (JO_ZERO(k); k < mesh->data.polygon_count; ++k)
        mesh->data.attributes[k].sort &= (unsigned char)~JO_3D_UNIT_NORMAL;
}

void                                        jo_3d_compute_mesh_normals(jo_3d_mesh * const mesh)
{
    jo_3d_polygon                           *p;
    const jo_pos3D_fixed                    *v[4];
    long long                               a[3];
    long long                               b[3];
    long long                               n[3];
    long long                               length;
    unsigned int                            k;
    int                                     c;

    jo_3d_mesh_normals_changed(mesh);
    for (JO_ZERO(k), p = mesh->data.polygons; k < mesh->data.polygon_count; ++k, ++p)
    {
        for (JO_ZERO(c); c < 4; ++c)
            v[c] = &mesh->data.points[p->vertices[c]];
        a[0] = v[2]->x - v[0]->x;
        a[1] = v[2]->y - v[0]->y;
        a[2] = v[2]->z - v[0]->z;
        b[0] = v[3]->x - v[1]->x;
        b[1] = v[3]->y - v[1]->y;
        b[2] = v[3]->z - v[1]->z;
        // (b x a: toward the outside of a polygon that is clockwise seen from the outside, the front face; a x b pointed inside,
        // the reflection was upside down)
        n[0] = b[1] * a[2] - b[2] * a[1];
        n[1] = b[2] * a[0] - b[0] * a[2];
        n[2] = b[0] * a[1] - b[1] * a[0];
        // (smaller until the squares fit in 32 bits: only the direction is kept)
        while (JO_MAX(JO_MAX(JO_ABS(n[0]), JO_ABS(n[1])), JO_ABS(n[2])) > 0x7fff)
        {
            n[0] >>= 1;
            n[1] >>= 1;
            n[2] >>= 1;
        }
        // (bigger when small: the precision of the square root)
        while (JO_MAX(JO_MAX(JO_ABS(n[0]), JO_ABS(n[1])), JO_ABS(n[2])) < 0x2000 && (n[0] | n[1] | n[2]) != 0)
        {
            n[0] <<= 1;
            n[1] <<= 1;
            n[2] <<= 1;
        }
        length = (long long)jo_sqrt((unsigned int)(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]));
        if (length == 0)
        {
            p->normal.x = 0;
            p->normal.y = -JO_FIXED_1;
            p->normal.z = 0;
            continue;
        }
        p->normal.x = (jo_fixed)((n[0] << 16) / length);
        p->normal.y = (jo_fixed)((n[1] << 16) / length);
        p->normal.z = (jo_fixed)((n[2] << 16) / length);
    }
}

static bool                                 jo_3d_draw_environment_polygon(const jo_3d_polygon_loop * const k, const jo_3d_polygon * const p,
                                                                           const jo_3d_polygon_attribute * const a);

/** @brief Draw a polygon with the tile of the environment map (see __jo_3d_draw_polygon_slow()), set by
 *  jo_3d_set_mesh_environment(): the code of the environment maps only in the programs that use them (about 1 KB) */
static bool                                 (*__jo_3d_environment_polygon)(const jo_3d_polygon_loop * const k, const jo_3d_polygon * const p,
                                                                           const jo_3d_polygon_attribute * const a) = JO_NULL;

/** @brief More places in the table of the environment maps, all free */
JO_LOW_WORK_RAM_CODE
static bool                                 jo_3d_environment_grow(void)
{
    jo_3d_environment                       *places;
    unsigned int                            used;
    unsigned int                            added;

    used = (unsigned int)__jo_3d_environment_places * sizeof(*places);
    added = JO_3D_ENVIRONMENT_MESHES * sizeof(*places);
    if ((places = (jo_3d_environment *)jo_malloc(used + added)) == JO_NULL)
        return (false);
    jo_memset((unsigned char *)places + used, 0, added);
    if (__jo_3d_environments != JO_NULL)
    {
        jo_memcpy(places, __jo_3d_environments, used);
        jo_free(__jo_3d_environments);
    }
    __jo_3d_environments = places;
    __jo_3d_environment_places += JO_3D_ENVIRONMENT_MESHES;
    return (true);
}

/** @brief The place of the environment map of a mesh: its last one given back, or a new one
 *  @return JO_NULL if there are too many
 */
static jo_3d_environment                    *jo_3d_environment_place(const jo_3d_mesh * const mesh)
{
    int                                     k;

    k = jo_3d_environment_of(&mesh->data);
    // (set again: the tiles of the last map given back when they are the last sprite, else they were lost)
    if (k >= 0 && jo_3d_environment_gives_back(k))
    {
        jo_sprite_free_from(__jo_3d_environments[k].first_sprite);
        k = -1;
    }
    if (k < 0)
        for (JO_ZERO(k); k < __jo_3d_environment_places && __jo_3d_environments[k].key != JO_NULL; ++k)
            ;
    if (k >= __jo_3d_environment_places && !jo_3d_environment_grow())
        return (JO_NULL);
    jo_3d_environment_release(&__jo_3d_environments[k], false);
    return (&__jo_3d_environments[k]);
}

JO_LOW_WORK_RAM_CODE
bool                                        jo_3d_set_mesh_environment(jo_3d_mesh * const mesh, const int sprite_id, const int tiles)
{
    jo_3d_environment                       *e;
    const jo_texture_definition             *texture;
    const unsigned char                     *pixels;
    unsigned char                           *data;
    jo_img                                  img;
    jo_img_8bits                            img8;
    bool                                    palette;
    int                                     size;
    int                                     i;
    int                                     j;
    int                                     y;
    int                                     tw;
    int                                     th;
    int                                     id;

    if (mesh == JO_NULL || sprite_id < 0 || sprite_id >= JO_MAX_SPRITE || tiles < 1)
        return (false);
    palette = __jo_sprite_pic[sprite_id].color_mode == JO_VDP1_TEXTURE_SIZE_SHIFT_256_COLORS;
    if (!palette && __jo_sprite_pic[sprite_id].color_mode != JO_VDP1_TEXTURE_SIZE_SHIFT_32K_COLORS)
        return (false);
    texture = &__jo_sprite_def[sprite_id];
    tw = texture->width / tiles;
    th = texture->height / tiles;
    if (JO_MOD_POW2(tw, 8) != 0 || tw == 0 || th == 0 || th * tiles * tiles > 0xffff)
        return (false);
    if ((e = jo_3d_environment_place(mesh)) == JO_NULL)
        return (false);
    // The tiles one under the other (tile (i, j) from the line (j * tiles + i) * th, see jo_3d_environment_tile()); the
    // picture read in the VRAM (it may still be on its way there: the DMA). 256 colors: a byte per pixel, the colors of the
    // palette of the sprites (the 8 bits sprites of the 640 pixels modes)
    jo_dma_wait();
    size = palette ? 1 : (int)sizeof(jo_color);
    pixels = (const unsigned char *)(JO_VDP1_VRAM + JO_MULT_BY_8(texture->adr));
    if ((data = (unsigned char *)jo_malloc(tw * th * tiles * tiles * size)) == JO_NULL)
        return (false);
    for (JO_ZERO(j); j < tiles; ++j)
        for (JO_ZERO(i); i < tiles; ++i)
            for (JO_ZERO(y); y < th; ++y)
                jo_memcpy(data + ((j * tiles + i) * th + y) * tw * size, pixels + ((j * th + y) * texture->width + i * tw) * size, tw * size);
    if (palette)
    {
        img8.width = (unsigned short)tw;
        img8.height = (unsigned short)(th * tiles * tiles);
        img8.data = data;
        id = jo_sprite_add_8bits_image(&img8);
    }
    else
    {
        img.width = tw;
        img.height = th * tiles * tiles;
        img.data = (jo_color *)data;
        id = jo_sprite_add(&img);
    }
    jo_free(data);
    if (id < 0)
        return (false);
    __jo_3d_environment_polygon = jo_3d_draw_environment_polygon;
    e->key = &mesh->data;
    e->sprite = id;
    e->tiles = tiles;
    e->first_sprite = id;
    // (tw is a multiple of 8: the step of the tiles in units of 8 bytes is exact)
    e->tile_step = (unsigned int)JO_DIV_BY_8(th * tw * size);
    e->tile_size = ((unsigned int)JO_DIV_BY_8(tw) << 8) | (unsigned int)th;
    jo_3d_count_environments();
    // The normals of the polygons: the tiles
    jo_3d_compute_mesh_normals(mesh);
    return (true);
}

/** @brief The end codes of a 16 or 256 colors texture (see jo_sprite_add_end_codes()): disabled when the texture has none
 *  (the color 15 or 255 is a color of its picture)
 *  @param sprite_id Texture
 *  @return JO_VDP1_END_CODE_DISABLE or 0
 */
static  __jo_force_inline unsigned short    jo_3d_palette_end_code_mode(const int sprite_id)
{
    return (__jo_sprite_end_codes[sprite_id] ? 0 : JO_VDP1_END_CODE_DISABLE);
}

static unsigned short                        jo_3d_kept_draw_mode(const jo_3d_polygon_attribute * const attribute, const bool textured);

bool                                        jo_3d_set_mesh_polygon_environment(jo_3d_mesh * const mesh, const unsigned int index)
{
    jo_3d_polygon_attribute                 *a;
    int                                     k;

    k = mesh != JO_NULL ? jo_3d_environment_of(&mesh->data) : -1;
    if (k < 0 || index >= mesh->data.polygon_count)
        return (false);
    a = &mesh->data.attributes[index];
    a->texture_id = (unsigned short)__jo_3d_environments[k].sprite;
    JO_ADD_FLAG(a->sort, JO_3D_USE_TEXTURE);
    a->direction = JO_VDP1_DIRECTION_COMMAND(JO_VDP1_SPRITE_NO_FLIP);
    if (__jo_sprite_pic[a->texture_id].color_mode == JO_VDP1_TEXTURE_SIZE_SHIFT_256_COLORS)
    {
        // Textured by a tile of 256 colors: the colors of the palette of the sprites, as they are (no gouraud, no light)
        a->color = (unsigned short)__jo_sprite_attributes.color_table_index;
        a->draw_mode = (unsigned short)((JO_VDP1_COLOR_MODE_256_BANK | JO_VDP1_NO_GOURAUD | jo_3d_palette_end_code_mode(a->texture_id)) |
                                        JO_VDP1_DIRECTION_DRAW_MODE(JO_VDP1_SPRITE_NO_FLIP) | jo_3d_kept_draw_mode(a, true));
        a->sort = (a->sort & ~JO_3D_USE_LIGHT) | JO_3D_USE_PALETTE;
    }
    else if (__jo_3d_environments[k].mirror_width != 0)
    {
        // A mirror: 16 colors, those of the table of its picture
        a->color = (unsigned short)__jo_3d_environments[k].mirror_lut;
        a->draw_mode = (unsigned short)((a->draw_mode & ~JO_VDP1_COLOR_MODE_MASK) | JO_VDP1_COLOR_MODE_16_LOOKUP | JO_VDP1_END_CODE_DISABLE);
    }
    else
        // Textured by a tile (an RGB texture: the gouraud table of the polygon tints it)
        a->draw_mode = (a->draw_mode & ~JO_VDP1_COLOR_MODE_MASK) | JO_VDP1_COLOR_MODE_RGB;
    return (true);
}

bool                                        jo_3d_set_mesh_all_polygons_environment(jo_3d_mesh * const mesh)
{
    unsigned int                            index;

    if (mesh == JO_NULL || jo_3d_environment_of(&mesh->data) < 0)
        return (false);
    for (JO_ZERO(index); index < mesh->data.polygon_count; ++index)
        jo_3d_set_mesh_polygon_environment(mesh, index);
    return (true);
}

/** @brief The texel of the tiles of an environment map at a pixel of its picture (see jo_3d_set_mesh_environment(): the
 *  tiles one under the other) */
static  __jo_force_inline unsigned int      jo_3d_environment_texel(const jo_3d_environment * const e, const int tile_width,
                                                                    const int tile_height, const int x, const int y)
{
    return ((unsigned int)(((y / tile_height) * e->tiles + x / tile_width) * tile_height + y % tile_height) * (unsigned int)tile_width +
            (unsigned int)(x % tile_width));
}

/** @brief The size of a tile of an environment map (its width and height in pixels) */
static void                                 jo_3d_environment_tile_size(const jo_3d_environment * const e, int * const width, int * const height)
{
    *width = (int)JO_MULT_BY_8(e->tile_size >> 8);
    *height = (int)(e->tile_size & 0xFF);
}

/** @brief A texel added to the sums of its cell (see jo_3d_environment_make_grid()) */
static  __jo_force_inline void              jo_3d_environment_add_texel(unsigned int * const s, const unsigned int c)
{
    s[0] += c & JO_3D_ENVIRONMENT_COMPONENT;
    s[1] += (c >> JO_3D_ENVIRONMENT_GREEN_SHIFT) & JO_3D_ENVIRONMENT_COMPONENT;
    s[2] += (c >> JO_3D_ENVIRONMENT_BLUE_SHIFT) & JO_3D_ENVIRONMENT_COMPONENT;
    ++s[3];
}

/** @brief The colors of the cells of a smooth environment map, from its tiles in the VRAM (the mean of each cell, or its
 *  center only: the live reflection at each frame) */
static void                                 jo_3d_environment_make_grid(jo_3d_environment * const e, const bool center_only)
{
    const volatile jo_color                 *tiles;
    unsigned int                            (*sums)[JO_3D_ENVIRONMENT_SUMS];
    unsigned int                            *s;
    unsigned char                           *columns;
    unsigned int                            texel;
    unsigned int                            pair;
    int                                     tw;
    int                                     th;
    int                                     row;
    int                                     cell;
    int                                     i;
    int                                     j;
    int                                     x;
    int                                     y;

    tiles = (const volatile jo_color *)(JO_VDP1_VRAM + JO_MULT_BY_8(__jo_sprite_def[e->sprite].adr));
    jo_3d_environment_tile_size(e, &tw, &th);
    sums = center_only ? JO_NULL : (unsigned int (*)[JO_3D_ENVIRONMENT_SUMS])jo_malloc(JO_3D_ENVIRONMENT_GRID * JO_3D_ENVIRONMENT_GRID * sizeof(*sums));
    columns = sums == JO_NULL ? JO_NULL : (unsigned char *)jo_malloc((unsigned int)(tw * e->tiles));
    if (columns == JO_NULL)
    {
        if (sums != JO_NULL)
            jo_free(sums);
        for (JO_ZERO(cell); cell < JO_3D_ENVIRONMENT_GRID * JO_3D_ENVIRONMENT_GRID; ++cell)
            e->grid[cell] = tiles[e->grid_texels[cell]];
        return;
    }
    // The mean of each cell: the texels read in the order of the VRAM, the cell of each column computed once
    jo_memset(sums, 0, JO_3D_ENVIRONMENT_GRID * JO_3D_ENVIRONMENT_GRID * sizeof(*sums));
    for (JO_ZERO(x); x < tw * e->tiles; ++x)
        columns[x] = (unsigned char)(x * JO_3D_ENVIRONMENT_GRID / (tw * e->tiles));
    JO_ZERO(texel);
    for (JO_ZERO(j); j < e->tiles; ++j)
        for (JO_ZERO(i); i < e->tiles; ++i)
            for (JO_ZERO(y); y < th; ++y)
            {
                row = ((j * th + y) * JO_3D_ENVIRONMENT_GRID / (th * e->tiles)) * JO_3D_ENVIRONMENT_GRID;
                // (2 texels per read: an access to the VRAM is slow, a tile is 8 texels wide at least)
                for (JO_ZERO(x); x < tw; x += 2, texel += 2)
                {
                    pair = *(const volatile unsigned int *)&tiles[texel];
                    jo_3d_environment_add_texel(sums[row + columns[i * tw + x]], pair >> JO_3D_ENVIRONMENT_PAIR_SHIFT);
                    jo_3d_environment_add_texel(sums[row + columns[i * tw + x + 1]], pair);
                }
            }
    for (JO_ZERO(cell); cell < JO_3D_ENVIRONMENT_GRID * JO_3D_ENVIRONMENT_GRID; ++cell)
    {
        s = sums[cell];
        if (s[3] != 0)
            e->grid[cell] = (jo_color)(JO_COLOR_SATURN_MSB | (s[0] / s[3]) | ((s[1] / s[3]) << JO_3D_ENVIRONMENT_GREEN_SHIFT) |
                                       ((s[2] / s[3]) << JO_3D_ENVIRONMENT_BLUE_SHIFT));
        else
            e->grid[cell] = tiles[e->grid_texels[cell]];
    }
    jo_free(columns);
    jo_free(sums);
}

/** @brief The normal at each point of a mesh: the mean of the normals of its polygons, the points at the same place welded
 *  (a mesh made of separate quads: its edges smooth too)
 *  @return A block to free (jo_free()), the normals then the place of an int for each point; JO_NULL if out of memory
 */
static jo_fixed                             (*jo_3d_point_normals(const jo_3d_mesh * const mesh))[3]
{
    const jo_pos3D_fixed                    *points;
    jo_fixed                                (*normals)[3];
    jo_vector_fixed                         n;
    unsigned int                            *hash;
    unsigned int                            *welded;
    unsigned int                            count;
    unsigned int                            size;
    unsigned int                            h;
    unsigned int                            k;
    unsigned int                            q;
    int                                     c;

    points = mesh->data.points;
    count = mesh->data.point_count;
    for (size = 1; size < count * JO_3D_ENVIRONMENT_HASH_FACTOR; size = JO_MULT_BY_2(size))
        ;
    normals = (jo_fixed (*)[3])jo_malloc(count * (sizeof(*normals) + sizeof(unsigned int)));
    hash = (unsigned int *)jo_malloc((size + count) * sizeof(unsigned int));
    if (normals == JO_NULL || hash == JO_NULL)
    {
        if (normals != JO_NULL)
            jo_free(normals);
        if (hash != JO_NULL)
            jo_free(hash);
        return (JO_NULL);
    }
    // (each point: the first point at its place, by a hash of its position, open addressing)
    welded = hash + size;
    for (JO_ZERO(k); k < size; ++k)
        hash[k] = 0xffffffffu;
    for (JO_ZERO(k); k < count; ++k)
    {
        h = (unsigned int)points[k].x * 73856093u ^ (unsigned int)points[k].y * 19349663u ^ (unsigned int)points[k].z * 83492791u;
        // (the high bits folded: the points at whole positions have their low 16 bits at 0, all in the same cell)
        h = (h ^ (h >> 16)) & (size - 1);
        while (hash[h] != 0xffffffffu && (points[hash[h]].x != points[k].x || points[hash[h]].y != points[k].y || points[hash[h]].z != points[k].z))
            h = (h + 1) & (size - 1);
        if (hash[h] == 0xffffffffu)
            hash[h] = k;
        welded[k] = hash[h];
        JO_ZERO(normals[k][0]);
        JO_ZERO(normals[k][1]);
        JO_ZERO(normals[k][2]);
    }
    for (JO_ZERO(k); k < mesh->data.polygon_count; ++k)
        for (JO_ZERO(c); c < 4; ++c)
        {
            // (a triangle repeats its last vertex: counted once)
            if (c == 3 && mesh->data.polygons[k].vertices[3] == mesh->data.polygons[k].vertices[2])
                continue;
            q = welded[mesh->data.polygons[k].vertices[c]];
            normals[q][0] += mesh->data.polygons[k].normal.x;
            normals[q][1] += mesh->data.polygons[k].normal.y;
            normals[q][2] += mesh->data.polygons[k].normal.z;
        }
    for (JO_ZERO(k); k < count; ++k)
    {
        q = welded[k];
        n.x = normals[q][0];
        n.y = normals[q][1];
        n.z = normals[q][2];
        jo_vector_fixed_normalize(&n, &n);
        normals[k][0] = n.x;
        normals[k][1] = n.y;
        normals[k][2] = n.z;
    }
    jo_free(hash);
    return (normals);
}

bool                                        jo_3d_set_mesh_environment_smooth(jo_3d_mesh * const mesh, const bool smooth)
{
    jo_3d_environment                       *e;
    int                                     tw;
    int                                     th;
    int                                     cell;
    int                                     other;
    int                                     k;

    k = mesh != JO_NULL ? jo_3d_environment_of(&mesh->data) : -1;
    if (k < 0)
        return (false);
    e = &__jo_3d_environments[k];
    // (a mirror has its normals too: not to free, and no gouraud tables)
    if (e->mirror_width != 0)
        return (!smooth);
    if (!smooth)
    {
        if (e->point_normals != JO_NULL)
            jo_free(e->point_normals);
        e->point_normals = JO_NULL;
        jo_3d_environment_free_tables(e);
        return (true);
    }
    if (e->point_normals != JO_NULL)
        return (true);
    if (__jo_sprite_pic[e->sprite].color_mode != JO_VDP1_TEXTURE_SIZE_SHIFT_32K_COLORS)
        return (false);
    if (e->grid == JO_NULL)
    {
        e->grid = (jo_color *)jo_malloc(JO_3D_ENVIRONMENT_GRID * JO_3D_ENVIRONMENT_GRID * sizeof(jo_color));
        e->grid_texels = (unsigned int *)jo_malloc(JO_3D_ENVIRONMENT_GRID * JO_3D_ENVIRONMENT_GRID * sizeof(unsigned int));
        if (e->grid == JO_NULL || e->grid_texels == JO_NULL)
        {
            jo_3d_environment_release(e, false);
            return (false);
        }
        // (the cells of the same picture, of another mesh: copied)
        for (JO_ZERO(other); other < __jo_3d_environment_places; ++other)
            if (other != k && __jo_3d_environments[other].grid != JO_NULL && __jo_3d_environments[other].sprite == e->sprite &&
                __jo_3d_environments[other].tiles == e->tiles)
                break;
        if (other < __jo_3d_environment_places)
        {
            jo_memcpy(e->grid, __jo_3d_environments[other].grid, JO_3D_ENVIRONMENT_GRID * JO_3D_ENVIRONMENT_GRID * sizeof(jo_color));
            jo_memcpy(e->grid_texels, __jo_3d_environments[other].grid_texels,
                      JO_3D_ENVIRONMENT_GRID * JO_3D_ENVIRONMENT_GRID * sizeof(unsigned int));
        }
        else
        {
            jo_3d_environment_tile_size(e, &tw, &th);
            for (JO_ZERO(cell); cell < JO_3D_ENVIRONMENT_GRID * JO_3D_ENVIRONMENT_GRID; ++cell)
                e->grid_texels[cell] = jo_3d_environment_texel(e, tw, th,
                                                               ((cell % JO_3D_ENVIRONMENT_GRID) * 2 + 1) * tw * e->tiles / (JO_3D_ENVIRONMENT_GRID * 2),
                                                               ((cell / JO_3D_ENVIRONMENT_GRID) * 2 + 1) * th * e->tiles / (JO_3D_ENVIRONMENT_GRID * 2));
            jo_dma_wait();
            jo_3d_environment_make_grid(e, false);
        }
    }
    e->smooth_tables = jo_3d_add_gouraud_tables(JO_NULL, mesh->data.polygon_count * JO_3D_CLIP_GOURAUD_SETS);
    if (e->smooth_tables != 0)
        e->smooth_polygons = mesh->data.polygon_count;
    e->point_count = mesh->data.point_count;
    if (e->smooth_tables == 0 || (e->point_normals = jo_3d_point_normals(mesh)) == JO_NULL)
    {
        jo_3d_set_mesh_environment_smooth(mesh, false);
        return (false);
    }
    e->point_colors = (unsigned int *)(e->point_normals + e->point_count);
    __jo_vdp1_view_changed = true;
    return (true);
}

/** @brief Write the strips of the picture of a mirror (4 bits per pixel), one under the other: for each width, the strips from the
 *  left of the picture to its right, each one with all the lines
 *  @param to JO_NULL: only counted
 *  @param first The first strip of each width (output, / 8)
 *  @return Bytes
 */
static unsigned int                         jo_3d_mirror_make_strips(const unsigned char * const from, const int width, const int height,
                                                                      unsigned char * const to, unsigned int * const first)
{
    unsigned int                            bytes;
    const unsigned char                     *line;
    int                                     column;
    int                                     strip;
    int                                     k;
    int                                     x;
    int                                     y;

    JO_ZERO(bytes);
    for (JO_ZERO(k); k < JO_3D_MIRROR_WIDTHS; ++k)
    {
        strip = __jo_3d_mirror_widths[k];
        first[k] = JO_DIV_BY_8(bytes);
        for (JO_ZERO(column); column + strip <= width; column += __jo_3d_mirror_steps[k])
            for (JO_ZERO(y); y < height; ++y)
            {
                line = from + JO_DIV_BY_2(y * width + column);
                // (the steps are even: 2 pixels in a byte stay together)
                for (JO_ZERO(x); x < JO_DIV_BY_2(strip); ++x, ++bytes)
                    if (to != JO_NULL)
                        to[bytes] = line[x];
            }
    }
    return (bytes);
}

/** @brief The end of a mirror: its points, then its place in the table is taken
 *  @param e Its place, the size of its picture, its strips and its colors known
 *  @param sprite The sprite of the strips
 */
static bool                                 jo_3d_environment_make_mirror(jo_3d_environment * const e, jo_3d_mesh * const mesh, const int sprite)
{
    jo_3d_compute_mesh_normals(mesh);
    if ((e->point_normals = jo_3d_point_normals(mesh)) == JO_NULL)
        return (false);
    e->point_count = mesh->data.point_count;
    e->point_colors = (unsigned int *)(e->point_normals + e->point_count);
    e->key = &mesh->data;
    e->sprite = sprite;
    e->first_sprite = sprite;
    JO_ZERO(e->tiles);
    __jo_3d_environment_polygon = jo_3d_draw_environment_polygon;
    jo_3d_count_environments();
    return (true);
}

bool                                        jo_3d_set_mesh_environment_mirror(jo_3d_mesh * const mesh, const int sprite_id)
{
    jo_3d_environment                       *e;
    const jo_texture_definition             *texture;
    const unsigned char                     *pixels;
    unsigned char                           *strips;
    unsigned int                            bytes;
    int                                     id;

    if (mesh == JO_NULL || sprite_id < 0 || sprite_id >= JO_MAX_SPRITE || __jo_sprite_lut[sprite_id] == 0)
        return (false);
    texture = &__jo_sprite_def[sprite_id];
    if (texture->width > __jo_3d_mirror_widths[JO_3D_MIRROR_WIDTHS - 1] || JO_MOD_POW2(texture->height, 2) != 0)
        return (false);
    if ((e = jo_3d_environment_place(mesh)) == JO_NULL)
        return (false);
    jo_dma_wait();
    pixels = (const unsigned char *)(JO_VDP1_VRAM + JO_MULT_BY_8(texture->adr));
    bytes = jo_3d_mirror_make_strips(pixels, texture->width, texture->height, JO_NULL, e->mirror_address);
    if ((strips = (unsigned char *)jo_malloc(bytes)) == JO_NULL)
        return (false);
    jo_3d_mirror_make_strips(pixels, texture->width, texture->height, strips, e->mirror_address);
    // (one sprite for all of them, 8 pixels wide: only its place in the VRAM is used)
    id = jo_sprite_add_4bits_lut(strips, JO_3D_MIRROR_SPRITE_WIDTH, (unsigned short)(bytes / (JO_3D_MIRROR_SPRITE_WIDTH / 2)),
                                 (const jo_color *)(JO_VDP1_VRAM + JO_MULT_BY_8(__jo_sprite_lut[sprite_id])));
    jo_free(strips);
    if (id < 0)
        return (false);
    e->mirror_width = texture->width;
    e->mirror_height = texture->height;
    e->mirror_lut = __jo_sprite_lut[id];
    return (jo_3d_environment_make_mirror(e, mesh, id));
}

bool                                        jo_3d_share_mesh_environment_mirror(jo_3d_mesh * const mesh, const jo_3d_mesh * const from,
                                                                                const jo_color * const lut)
{
    const jo_3d_environment                 *shared;
    jo_3d_environment                       *e;
    int                                     k;

    if (mesh == JO_NULL || from == JO_NULL || mesh == from || (k = jo_3d_environment_of(&from->data)) < 0 || __jo_3d_environments[k].mirror_width == 0)
        return (false);
    // (the table may move)
    if ((e = jo_3d_environment_place(mesh)) == JO_NULL || (k = jo_3d_environment_of(&from->data)) < 0)
        return (false);
    shared = &__jo_3d_environments[k];
    e->mirror_width = shared->mirror_width;
    e->mirror_height = shared->mirror_height;
    jo_memcpy(e->mirror_address, shared->mirror_address, sizeof(e->mirror_address));
    e->mirror_lut = lut == JO_NULL ? shared->mirror_lut : JO_DIV_BY_8((unsigned int)lut - JO_VDP1_VRAM);
    return (jo_3d_environment_make_mirror(e, mesh, shared->sprite));
}

int                                         jo_3d_get_mesh_environment_sprite(const jo_3d_mesh * const mesh)
{
    int                                     k;

    k = mesh != JO_NULL ? jo_3d_environment_of(&mesh->data) : -1;
    return (k < 0 ? -1 : __jo_3d_environments[k].sprite);
}

/** @brief A component of the most gouraud of a point lowered for a polygon around it (see jo_3d_environment_spread()) */
static unsigned int                         jo_3d_environment_lower(const unsigned int most, const unsigned char * const brightest)
{
    unsigned int                            lowered;
    unsigned int                            value;
    int                                     c;

    JO_ZERO(lowered);
    for (JO_ZERO(c); c < 3; ++c)
    {
        value = JO_3D_ENVIRONMENT_NEUTRAL + JO_3D_ENVIRONMENT_COMPONENT - brightest[c];
        lowered |= JO_MIN(value, (most >> (c * JO_3D_ENVIRONMENT_FIELD_BITS)) & JO_3D_ENVIRONMENT_COMPONENT) << (c * JO_3D_ENVIRONMENT_FIELD_BITS);
    }
    return (lowered);
}

bool                                        jo_3d_set_mesh_polygon_varnish(jo_3d_mesh * const mesh, const unsigned int index)
{
    jo_3d_environment                       *e;
    const jo_pos3D_fixed                    *points;
    const jo_pos3D_fixed                    *corner;
    unsigned char                           brightest[3];
    unsigned int                            point;
    int                                     k;
    int                                     i;

    k = mesh != JO_NULL ? jo_3d_environment_of(&mesh->data) : -1;
    if (k < 0 || index >= mesh->data.polygon_count || !jo_3d_set_mesh_environment_smooth(mesh, true))
        return (false);
    e = &__jo_3d_environments[k];
    points = mesh->data.points;
    if (e->varnish == JO_NULL)
    {
        e->varnish = (unsigned int *)jo_malloc(e->point_count * sizeof(*e->varnish) + mesh->data.polygon_count);
        if (e->varnish == JO_NULL)
            return (false);
        for (JO_ZERO(point); point < e->point_count; ++point)
            e->varnish[point] = JO_3D_ENVIRONMENT_FIELDS(JO_3D_ENVIRONMENT_COMPONENT);
        jo_memset(e->varnish + e->point_count, 0, mesh->data.polygon_count);
    }
    ((unsigned char *)(e->varnish + e->point_count))[index] = 1;
    // (the limit at the points, welded, not in the polygon: the light goes on from a polygon to the next one)
    __jo_3d_brightest_texel(&mesh->data.attributes[index], brightest);
    for (JO_ZERO(i); i < 4; ++i)
    {
        corner = &points[mesh->data.polygons[index].vertices[i]];
        for (JO_ZERO(point); point < e->point_count; ++point)
            if (points[point].x == corner->x && points[point].y == corner->y && points[point].z == corner->z)
                e->varnish[point] = jo_3d_environment_lower(e->varnish[point], brightest);
    }
    return (true);
}

/*
** Shapes of a mesh (see jo_3d_create_mesh_shape()): a coordinate is a value x 2^(8 + shift) in 16.16, a component of a normal
** a value of 14 bits after the point. A value x a weight in 16.16 is on 32 bits: the sums of the products are computed modulo
** 2^32, only the result has to fit
*/

/** @brief Coordinates of a shape: the bits after the point (shift 0), the biggest value */
# define JO_3D_SHAPE_POINT_SHIFT            (8)
# define JO_3D_SHAPE_VALUE_MAX              (0x7FFF)
/** @brief Components of a normal: 1.0, and the bits dropped from a 16.16 number */
# define JO_3D_SHAPE_NORMAL_SHIFT           (2)
/** @brief The lengths of the mixed normals (0 to 2), in a table read with the top bits of the square of the length */
# define JO_3D_SHAPE_LENGTHS                (256)
# define JO_3D_SHAPE_LENGTH_SHIFT           (22)

/** @brief 1024 / length: a component of a mixed normal (14 bits after the point) x 1024 / length is 1.0 in 8.24 */
static unsigned short                       __jo_3d_shape_inverses[JO_3D_SHAPE_LENGTHS];

/** @brief The values of a shape one after the other: its points, the normals of its polygons, the normals at its points */
static  __jo_force_inline const short       *jo_3d_shape_values(const jo_3d_mesh_shape * const shape)
{
    return ((const short *)(shape + 1));
}

JO_LOW_WORK_RAM_CODE
static void                                 jo_3d_shape_make_inverses(void)
{
    unsigned int                            k;

    // (the length at the middle of the entry k: sqrt((k + 1/2) / 64))
    for (JO_ZERO(k); k < JO_3D_SHAPE_LENGTHS; ++k)
        __jo_3d_shape_inverses[k] = (unsigned short)((1024u << 12) / jo_sqrt((2 * k + 1) << 17));
}

JO_LOW_WORK_RAM_CODE
jo_3d_mesh_shape                            *jo_3d_create_mesh_shape(jo_3d_mesh * const mesh)
{
    jo_3d_mesh_shape                        *shape;
    jo_fixed                                (*normals)[3];
    const jo_fixed                          *points;
    short                                   *values;
    jo_fixed                                largest;
    unsigned int                            shift;
    unsigned int                            count;
    unsigned int                            k;

    if (mesh == JO_NULL)
        return (JO_NULL);
    jo_3d_compute_mesh_normals(mesh);
    if ((normals = jo_3d_point_normals(mesh)) == JO_NULL)
        return (JO_NULL);
    count = mesh->data.point_count * 3;
    shape = (jo_3d_mesh_shape *)jo_malloc(sizeof(*shape) + (2 * count + mesh->data.polygon_count * 3) * sizeof(short));
    if (shape != JO_NULL)
    {
        points = (const jo_fixed *)mesh->data.points;
        JO_ZERO(largest);
        for (JO_ZERO(k); k < count; ++k)
            largest = JO_MAX(largest, JO_ABS(points[k]));
        for (JO_ZERO(shift); (largest >> (JO_3D_SHAPE_POINT_SHIFT + shift)) > JO_3D_SHAPE_VALUE_MAX; ++shift)
            ;
        shape->point_count = mesh->data.point_count;
        shape->polygon_count = mesh->data.polygon_count;
        shape->shift = shift;
        values = (short *)(shape + 1);
        for (JO_ZERO(k); k < count; ++k)
            *values++ = (short)(points[k] >> (JO_3D_SHAPE_POINT_SHIFT + shift));
        for (JO_ZERO(k); k < mesh->data.polygon_count; ++k)
        {
            *values++ = (short)(mesh->data.polygons[k].normal.x >> JO_3D_SHAPE_NORMAL_SHIFT);
            *values++ = (short)(mesh->data.polygons[k].normal.y >> JO_3D_SHAPE_NORMAL_SHIFT);
            *values++ = (short)(mesh->data.polygons[k].normal.z >> JO_3D_SHAPE_NORMAL_SHIFT);
        }
        for (JO_ZERO(k); k < count; ++k)
            *values++ = (short)((&normals[0][0])[k] >> JO_3D_SHAPE_NORMAL_SHIFT);
        if (__jo_3d_shape_inverses[0] == 0)
            jo_3d_shape_make_inverses();
    }
    jo_free(normals);
    return (shape);
}

JO_LOW_WORK_RAM_CODE
bool                                        jo_3d_make_mesh_shape_difference(jo_3d_mesh_shape * const shape, const jo_3d_mesh_shape * const from)
{
    const short                             *other;
    short                                   *values;
    unsigned int                            total;
    unsigned int                            k;
    int                                     value;

    if (shape == JO_NULL || from == JO_NULL || shape->point_count != from->point_count || shape->polygon_count != from->polygon_count ||
        shape->shift != from->shift)
        return (false);
    values = (short *)(shape + 1);
    other = jo_3d_shape_values(from);
    total = (2 * shape->point_count + shape->polygon_count) * 3;
    for (JO_ZERO(k); k < total; ++k)
    {
        value = values[k] - other[k];
        values[k] = (short)JO_CLAMP(value, -JO_3D_SHAPE_VALUE_MAX, JO_3D_SHAPE_VALUE_MAX);
    }
    return (true);
}

/** @brief The sum of the next value of each shape x its weight (the values are walked) */
static  __jo_force_inline unsigned int      jo_3d_shape_sum(const short ** const values, const int * const weights, const int count)
{
    unsigned int                            sum;
    int                                     i;

    JO_ZERO(sum);
    for (JO_ZERO(i); i < count; ++i)
        sum += (unsigned int)*values[i]++ * (unsigned int)weights[i];
    return (sum);
}

/** @brief The next normals of a mix, unit vectors
 *  @param normal The first normal
 *  @param stride From a normal to the next one (in jo_fixed)
 *  @param total Number of normals
 */
static  __jo_force_inline void              jo_3d_shape_normals(const short ** const values, const int * const weights, const int count,
                                                                jo_fixed *normal, const unsigned int stride, unsigned int total)
{
    unsigned int                            length;
    int                                     inverse;
    int                                     x;
    int                                     y;
    int                                     z;

    for (; total != 0; --total, normal += stride)
    {
        x = (int)jo_3d_shape_sum(values, weights, count) >> 16;
        y = (int)jo_3d_shape_sum(values, weights, count) >> 16;
        z = (int)jo_3d_shape_sum(values, weights, count) >> 16;
        length = ((unsigned int)(x * x) + (unsigned int)(y * y) + (unsigned int)(z * z)) >> JO_3D_SHAPE_LENGTH_SHIFT;
        inverse = __jo_3d_shape_inverses[JO_MIN(length, JO_3D_SHAPE_LENGTHS - 1u)];
        normal[0] = jo_shift_right8(x * inverse);
        normal[1] = jo_shift_right8(y * inverse);
        normal[2] = jo_shift_right8(z * inverse);
    }
}

/** @brief jo_3d_mix_mesh_shapes() for a number of shapes known by the compiler
 *  @param scales The weights of the points (the shapes on the same scale)
 *  @param scale The scale of the points
 *  @param normals The normals at the points of a smooth reflection, JO_NULL: none
 */
static  __jo_force_inline void              jo_3d_shape_mix(jo_3d_mesh * const mesh, const short ** const values, const int * const scales,
                                                            const int * const weights, const int count, const int scale,
                                                            jo_fixed (* const normals)[3])
{
    jo_fixed                                *point;
    unsigned int                            k;

    point = (jo_fixed *)mesh->data.points;
    for (k = mesh->data.point_count * 3; k != 0; --k)
        *point++ = jo_shift_right8((int)jo_3d_shape_sum(values, scales, count)) * scale;
    jo_3d_shape_normals(values, weights, count, (jo_fixed *)&mesh->data.polygons[0].normal, sizeof(jo_3d_polygon) / sizeof(jo_fixed),
                        mesh->data.polygon_count);
    if (normals != JO_NULL)
        jo_3d_shape_normals(values, weights, count, &normals[0][0], 3, mesh->data.point_count);
}

bool                                        jo_3d_mix_mesh_shapes(jo_3d_mesh * const mesh, const jo_3d_mesh_shape * const * const shapes,
                                                                  const jo_fixed * const weights, const int count)
{
    const short                             *values[JO_3D_MAX_MIXED_SHAPES];
    int                                     scales[JO_3D_MAX_MIXED_SHAPES];
    int                                     used[JO_3D_MAX_MIXED_SHAPES];
    jo_fixed                                (*normals)[3];
    unsigned int                            shift;
    int                                     total;
    int                                     k;

    JO_ZERO(shift);
    JO_ZERO(total);
    for (JO_ZERO(k); k < count; ++k)
    {
        if (weights[k] == 0)
            continue;
        if (total == JO_3D_MAX_MIXED_SHAPES || shapes[k]->point_count != mesh->data.point_count ||
            shapes[k]->polygon_count != mesh->data.polygon_count)
        {
#ifdef JO_DEBUG
            jo_core_error("Shape %d: too many shapes, or the shape of another mesh", k);
#endif
            return (false);
        }
        shift = JO_MAX(shift, shapes[k]->shift);
        values[total] = jo_3d_shape_values(shapes[k]);
        scales[total] = k;
        used[total] = weights[k];
        ++total;
    }
    if (total == 0)
        return (false);
    for (JO_ZERO(k); k < total; ++k)
        scales[k] = used[k] / (int)(1u << (shift - shapes[scales[k]]->shift));
    k = jo_3d_environment_of(&mesh->data);
    normals = k >= 0 ? __jo_3d_environments[k].point_normals : JO_NULL;
    k = (int)(1u << shift);
    // (a loop for each usual number of shapes, unrolled by the compiler)
    if (total == 1)
        jo_3d_shape_mix(mesh, values, scales, used, 1, k, normals);
    else if (total == 2)
        jo_3d_shape_mix(mesh, values, scales, used, 2, k, normals);
    else if (total == 3)
        jo_3d_shape_mix(mesh, values, scales, used, 3, k, normals);
    else
        jo_3d_shape_mix(mesh, values, scales, used, total, k, normals);
    return (true);
}

/** @brief The blocks of 2 x 2 texels of the tiles of an environment map seen in the image of its live reflection, and their pixels
 *  (see jo_3d_set_mesh_environment_live()). The image: the scene reflected by a mirror across the direction of the object,
 *  seen with the angle JO_3D_ENVIRONMENT_LIVE_ANGLE. The point (u, v) of the picture is the normal sin(b) (the reflection
 *  turned by 2 b): the ray of the camera at tan(2 b) = 2 sin(b) cos(b) / (1 - 2 sin(b)^2) from the axis of the image
 *  @param fill false: count them, true: write them
 *  @return The count
 */
static unsigned int                         jo_3d_environment_live_map(jo_3d_environment * const e, const jo_img * const image,
                                                                       const bool fill)
{
    const volatile jo_color                 *tiles;
    jo_color                                *s;
    jo_fixed                                focal;
    jo_fixed                                u;
    jo_fixed                                v;
    jo_fixed                                r2;
    jo_fixed                                scale;
    unsigned int                            count;
    unsigned int                            t;
    int                                     tw;
    int                                     th;
    int                                     width;
    int                                     height;
    int                                     x;
    int                                     y;
    int                                     px;
    int                                     py;

    jo_3d_environment_tile_size(e, &tw, &th);
    width = tw * e->tiles;
    height = th * e->tiles;
    // (the distance of the screen for the angle of the image, see __jo_3d_set_perspective())
#ifdef JO_PC
    focal = jo_fixed_div(jo_pc_projection_width_2() * jo_cos_angle(JO_DIV_BY_2(JO_3D_ENVIRONMENT_LIVE_ANGLE)),
#else
    focal = jo_fixed_div(__jo_screen.width_2 * jo_cos_angle(JO_DIV_BY_2(JO_3D_ENVIRONMENT_LIVE_ANGLE)),
#endif
                         jo_sin_angle(JO_DIV_BY_2(JO_3D_ENVIRONMENT_LIVE_ANGLE)));
    tiles = (const volatile jo_color *)(JO_VDP1_VRAM + JO_MULT_BY_8(__jo_sprite_def[e->sprite].adr));
    JO_ZERO(count);
    for (JO_ZERO(y); y < height; y += JO_3D_ENVIRONMENT_LIVE_BLOCK)
        for (JO_ZERO(x); x < width; x += JO_3D_ENVIRONMENT_LIVE_BLOCK)
        {
            u = (jo_fixed)((JO_INT_TO_FIXED(JO_MULT_BY_2(x + 1))) / width) - JO_FIXED_1;
            v = (jo_fixed)((JO_INT_TO_FIXED(JO_MULT_BY_2(y + 1))) / height) - JO_FIXED_1;
            r2 = jo_fixed_mult(u, u) + jo_fixed_mult(v, v);
            // (the rays of the camera behind it: the edge of the ball, out of the image)
            if (JO_MULT_BY_2(r2) >= JO_FIXED_1)
                continue;
            scale = jo_fixed_div(JO_MULT_BY_2(jo_fixed_sqrt(JO_FIXED_1 - r2)), JO_FIXED_1 - JO_MULT_BY_2(r2));
            px = JO_DIV_BY_2(image->width) + JO_FIXED_TO_INT(jo_fixed_mult(jo_fixed_mult(u, scale), focal));
            py = JO_DIV_BY_2(image->height) + JO_FIXED_TO_INT(jo_fixed_mult(jo_fixed_mult(v, scale), focal));
            if (px < 0 || py < 0 || px >= image->width || py >= image->height)
                continue;
            if (fill)
            {
                t = jo_3d_environment_texel(e, tw, th, x, y);
                e->live_texels[count] = (unsigned short)JO_DIV_BY_2(t);
                e->live_pixels[count] = (unsigned short)(py * image->width + px);
                s = &e->live_static[count * JO_3D_ENVIRONMENT_LIVE_TEXELS];
                s[0] = tiles[t];
                s[1] = tiles[t + 1];
                s[2] = tiles[t + tw];
                s[3] = tiles[t + tw + 1];
            }
            ++count;
        }
    return (count);
}

bool                                        jo_3d_set_mesh_environment_live(jo_3d_mesh * const mesh, const bool live)
{
    jo_3d_environment                       *e;
    const jo_img                            *image;
    volatile unsigned int                   *pairs;
    const unsigned int                      *s;
    unsigned int                            count;
    unsigned int                            i;
    int                                     tw;
    int                                     th;
    int                                     k;

    k = mesh != JO_NULL ? jo_3d_environment_of(&mesh->data) : -1;
    if (k < 0)
        return (false);
    e = &__jo_3d_environments[k];
    jo_3d_environment_tile_size(e, &tw, &th);
    pairs = (volatile unsigned int *)(JO_VDP1_VRAM + JO_MULT_BY_8(__jo_sprite_def[e->sprite].adr));
    if (!live)
    {
        // (the picture again)
        for (JO_ZERO(i); i < e->live_count; ++i)
        {
            s = (const unsigned int *)&e->live_static[i * JO_3D_ENVIRONMENT_LIVE_TEXELS];
            pairs[e->live_texels[i]] = s[0];
            pairs[e->live_texels[i] + JO_DIV_BY_2(tw)] = s[1];
        }
        if (e->grid != JO_NULL && e->live_count != 0)
            jo_3d_environment_make_grid(e, false);
        jo_3d_environment_release(e, true);
        return (true);
    }
    if (e->live_count != 0)
        return (true);
    image = jo_3d_render_to_image_get();
    if (image == JO_NULL || __jo_sprite_pic[e->sprite].color_mode != JO_VDP1_TEXTURE_SIZE_SHIFT_32K_COLORS ||
        (tw % JO_3D_ENVIRONMENT_LIVE_BLOCK) != 0 || (th % JO_3D_ENVIRONMENT_LIVE_BLOCK) != 0 ||
        JO_DIV_BY_2(tw * th * e->tiles * e->tiles) > 0xffff || image->width * image->height > 0xffff)
        return (false);
    jo_dma_wait();
    count = jo_3d_environment_live_map(e, image, false);
    e->live_texels = (unsigned short *)jo_malloc(count * sizeof(unsigned short));
    e->live_pixels = (unsigned short *)jo_malloc(count * sizeof(unsigned short));
    e->live_static = (jo_color *)jo_malloc(count * JO_3D_ENVIRONMENT_LIVE_TEXELS * sizeof(jo_color));
    e->live_last = (jo_color *)jo_malloc(count * sizeof(jo_color));
    if (count == 0 || e->live_texels == JO_NULL || e->live_pixels == JO_NULL || e->live_static == JO_NULL || e->live_last == JO_NULL)
    {
        jo_3d_set_mesh_environment_live(mesh, false);
        return (false);
    }
    e->live_count = jo_3d_environment_live_map(e, image, true);
    jo_memset(e->live_last, 0, count * sizeof(jo_color));
    return (true);
}

void                                        jo_3d_draw_environment_reflection(const jo_3d_mesh * const mesh, void (*draw)(void))
{
    jo_3d_environment                       *e;
    const jo_img                            *image;
    volatile unsigned int                   *pairs;
    const unsigned int                      *s;
    jo_pos3D_fixed                          normal;
    jo_angle                                angle;
    unsigned int                            c;
    unsigned int                            i;
    int                                     below;
    int                                     tw;
    int                                     th;
    int                                     k;

    k = mesh != JO_NULL ? jo_3d_environment_of(&mesh->data) : -1;
    if (k < 0 || __jo_3d_environments[k].live_count == 0 || (image = jo_3d_render_to_image_get()) == JO_NULL)
        return;
    e = &__jo_3d_environments[k];
    // The image of the frame before into the tiles (its transparent pixels: the picture)
    jo_3d_environment_tile_size(e, &tw, &th);
    below = JO_DIV_BY_2(tw);
    pairs = (volatile unsigned int *)(JO_VDP1_VRAM + JO_MULT_BY_8(__jo_sprite_def[e->sprite].adr));
    for (JO_ZERO(i); i < e->live_count; ++i)
    {
        c = image->data[e->live_pixels[i]];
        if (c == e->live_last[i])
            continue;
        e->live_last[i] = (jo_color)c;
        if (c != 0)
        {
            c |= c << JO_3D_ENVIRONMENT_PAIR_SHIFT;
            pairs[e->live_texels[i]] = c;
            pairs[e->live_texels[i] + below] = c;
        }
        else
        {
            s = (const unsigned int *)&e->live_static[i * JO_3D_ENVIRONMENT_LIVE_TEXELS];
            pairs[e->live_texels[i]] = s[0];
            pairs[e->live_texels[i] + below] = s[1];
        }
    }
    if (e->grid != JO_NULL)
        jo_3d_environment_make_grid(e, true);
    if (e->distance <= 0)
        return;
    // The scene reflected by the mirror across the direction of the object (through its center), seen along this
    // direction: what is behind the mirror cut by the near plane at the distance of the object
    angle = __jo_3d_perspective_angle;
    __jo_3d_set_perspective(JO_3D_ENVIRONMENT_LIVE_ANGLE);
    __jo_vdp1_near_z = JO_MAX(__jo_vdp1_near_z, e->distance);
    jo_3d_render_to_image_begin();
    jo_3d_push_matrix();
    {
        JO_3D_CURRENT_ROTATION = false;
        for (JO_ZERO(k); k < 3; ++k)
        {
            JO_3D_CURRENT_MATRIX[k][0] = e->basis[0][k];
            JO_3D_CURRENT_MATRIX[k][1] = e->basis[1][k];
            JO_3D_CURRENT_MATRIX[k][2] = e->basis[2][k];
            JO_ZERO(JO_3D_CURRENT_MATRIX[3][k]);
        }
        normal.x = e->basis[2][0];
        normal.y = e->basis[2][1];
        normal.z = e->basis[2][2];
        jo_3d_reflect_matrix(&normal, e->distance);
        jo_3d_set_mirror(true);
        *(volatile bool *)JO_CACHE_THROUGH(&__jo_3d_whole_polygons) = true;
        draw();
        *(volatile bool *)JO_CACHE_THROUGH(&__jo_3d_whole_polygons) = false;
        jo_3d_set_mirror(false);
    }
    jo_3d_pop_matrix();
    jo_3d_render_to_image_end();
    __jo_3d_set_perspective(angle);
}

/** @brief The cell of the colors of a smooth environment map for a normal (-1 to 1 to the right and down, see
 *  jo_3d_environment_axes()) */
static  __jo_force_inline int               jo_3d_environment_cell(const jo_fixed u, const jo_fixed v)
{
    int                                     i;
    int                                     j;

    i = (int)(((long long)(u + JO_FIXED_1) * JO_3D_ENVIRONMENT_GRID) >> 17);
    j = (int)(((long long)(v + JO_FIXED_1) * JO_3D_ENVIRONMENT_GRID) >> 17);
    return (JO_CLAMP(j, 0, JO_3D_ENVIRONMENT_GRID - 1) * JO_3D_ENVIRONMENT_GRID + JO_CLAMP(i, 0, JO_3D_ENVIRONMENT_GRID - 1));
}

# define JO_3D_ENVIRONMENT_COMPONENTS       (JO_3D_ENVIRONMENT_FIELDS(JO_3D_ENVIRONMENT_COMPONENT))
# define JO_3D_ENVIRONMENT_FIELD            (0x3FF)
/** @brief Added to a color minus the one of the polygon: neutral at 16, and 32 for a sum always positive (17 to 79). In the
 *  range of a gouraud color (0 to 31) when the 2 bits over a component are 01 */
# define JO_3D_ENVIRONMENT_GUARD            (JO_3D_ENVIRONMENT_COMPONENT + 1)
# define JO_3D_ENVIRONMENT_BIAS             (JO_3D_ENVIRONMENT_FIELDS(JO_3D_ENVIRONMENT_NEUTRAL + JO_3D_ENVIRONMENT_GUARD))
# define JO_3D_ENVIRONMENT_OVER             (JO_3D_ENVIRONMENT_FIELDS(3 * JO_3D_ENVIRONMENT_GUARD))

/** @brief A color of a point is computed (over its fields) */
# define JO_3D_ENVIRONMENT_COMPUTED         (1u << 31)

static  __jo_force_inline unsigned int      jo_3d_environment_spread(const unsigned int color)
{
    return ((color & JO_3D_ENVIRONMENT_COMPONENT) | ((color & (JO_3D_ENVIRONMENT_COMPONENT << JO_3D_ENVIRONMENT_GREEN_SHIFT)) << 5) |
            ((color & (JO_3D_ENVIRONMENT_COMPONENT << JO_3D_ENVIRONMENT_BLUE_SHIFT)) << 10));
}

static  __jo_force_inline unsigned int      jo_3d_environment_pack(const unsigned int fields)
{
    return ((fields & JO_3D_ENVIRONMENT_COMPONENT) | ((fields >> 5) & (JO_3D_ENVIRONMENT_COMPONENT << JO_3D_ENVIRONMENT_GREEN_SHIFT)) |
            ((fields >> 10) & (JO_3D_ENVIRONMENT_COMPONENT << JO_3D_ENVIRONMENT_BLUE_SHIFT)));
}

/** @brief The components of a gouraud color out of their range (a very contrasted reflection): clamped */
static __attribute__((noinline)) unsigned int   jo_3d_environment_clamp(const unsigned int fields)
{
    unsigned int                            clamped;
    unsigned int                            value;
    int                                     k;

    JO_ZERO(clamped);
    for (JO_ZERO(k); k < 3; ++k)
    {
        value = (fields >> (k * 10)) & JO_3D_ENVIRONMENT_FIELD;
        clamped |= (JO_CLAMP(value, (unsigned int)JO_3D_ENVIRONMENT_GUARD, JO_3D_ENVIRONMENT_GUARD + JO_3D_ENVIRONMENT_COMPONENT)) << (k * 10);
    }
    return (clamped);
}

/** @brief The 4 vertices of a polygon projected (transformed by this object, not behind the near plane, not far out of the
 *  view) */
static  __jo_force_inline bool              jo_3d_environment_projected(const jo_3d_polygon_loop * const k, const jo_3d_polygon * const p)
{
    int                                     i;

    for (JO_ZERO(i); i < 4; ++i)
        if (p->vertices[i] >= k->count || (k->vertices[p->vertices[i]].zc & (JO_3D_CODE_NEAR | JO_3D_CODE_VIEW)))
            return (false);
    return (true);
}

/** @brief The color reflected at a point (see jo_3d_environment_spread()): a point is on 4 polygons most of the time, its color
 *  computed once. The top bit: a black is not 0 */
static  __jo_force_inline unsigned int      jo_3d_environment_point_color(const jo_3d_polygon_loop * const k, jo_3d_environment * const e,
                                                                          const unsigned int point)
{
    const jo_fixed                          *n;
    unsigned int                            color;

    color = e->point_colors[point];
    if (color == 0)
    {
        n = e->point_normals[point];
        color = jo_3d_environment_spread(e->grid[jo_3d_environment_cell(jo_fixed_dot(n, k->state->env_axes[0]), jo_fixed_dot(n, k->state->env_axes[1]))]) |
                JO_3D_ENVIRONMENT_COMPUTED;
        e->point_colors[point] = color;
    }
    return (color & JO_3D_ENVIRONMENT_COMPONENTS);
}

/** @brief The place in the picture of a mirror of what a point reflects: its column and its line (16 bits each, JO_3D_MIRROR_FRACTION
 *  bits after the point), computed once. The top bit: computed
 *  @remarks The normal at the point, and where the point is: a flat panel reflects more than one point of the picture, each of its
 *  corners is seen from another direction. Half of this direction (a mirror turns the reflection twice as much as itself)
 */
static  __jo_force_inline unsigned int      jo_3d_mirror_place(const jo_3d_polygon_loop * const k, jo_3d_environment * const e, const unsigned int point)
{
    const jo_fixed                          *n;
    const jo_fixed                          *at;
    unsigned int                            place;
    jo_fixed                                u;
    jo_fixed                                v;

    place = e->point_colors[point];
    if (place != 0)
        return (place);
    n = e->point_normals[point];
    at = (const jo_fixed *)&k->state->ctx->points[point];
    u = jo_fixed_dot(n, k->state->env_axes[0]) + jo_fixed_mult(JO_3D_MIRROR_SHRINK(jo_fixed_dot(at, k->state->env_axes[0])), e->mirror_near);
    v = jo_fixed_dot(n, k->state->env_axes[1]) + jo_fixed_mult(JO_3D_MIRROR_SHRINK(jo_fixed_dot(at, k->state->env_axes[1])), e->mirror_near);
    u = JO_CLAMP(u, -JO_FIXED_1, JO_FIXED_1) + JO_FIXED_1;
    v = JO_CLAMP(v, -JO_FIXED_1, JO_FIXED_1) + JO_FIXED_1;
    place = JO_3D_ENVIRONMENT_COMPUTED | (((unsigned int)u * e->mirror_width) >> JO_3D_MIRROR_PLACE_SHIFT) << JO_3D_ENVIRONMENT_PAIR_SHIFT |
            ((unsigned int)v * e->mirror_height) >> JO_3D_MIRROR_PLACE_SHIFT;
    e->point_colors[point] = place;
    return (place);
}

/** @brief How much the reflection goes to the right of the picture from a corner to another one: dx - |dy| (pixels) */
static  __jo_force_inline int               jo_3d_mirror_to_the_right(const jo_3d_environment * const e, const unsigned int from, const unsigned int to)
{
    const int                               lines = ((int)JO_3D_MIRROR_LINE(to) - (int)JO_3D_MIRROR_LINE(from)) * (int)e->mirror_width;

    return (((int)JO_3D_MIRROR_COLUMN(to) - (int)JO_3D_MIRROR_COLUMN(from)) * (int)e->mirror_height - JO_ABS(lines));
}

/** @brief The window of the picture of a mirror that a polygon shows: the words of its texture (see jo_3d_cpu_context.texture_words)
 *  @param first The vertex at the top left of the window (output): the edge from it is the one whose reflection goes the most to the
 *         right of the picture. In the picture, not on the screen: a flank seen from its end is a narrow polygon, its window turned
 */
static unsigned int                         jo_3d_mirror_window(const jo_3d_polygon_loop * const k, jo_3d_environment * const e,
                                                                const jo_3d_polygon * const p, int * const first)
{
    unsigned int                            place[4];
    int                                     score;
    int                                     best;
    int                                     left;
    int                                     right;
    int                                     top;
    int                                     bottom;
    int                                     column;
    int                                     lines;
    int                                     line;
    int                                     width;
    int                                     strip;
    int                                     w;

    if (!k->state->env_ready)
        jo_3d_environment_axes(k->state, e);
    for (JO_ZERO(w); w < 4; ++w)
        place[w] = jo_3d_mirror_place(k, e, p->vertices[w]);
    JO_ZERO(*first);
    best = jo_3d_mirror_to_the_right(e, place[0], place[1]);
    for (w = 1; w < 4; ++w)
    {
        score = jo_3d_mirror_to_the_right(e, place[w], place[(w + 1) & 3]);
        if (score > best)
        {
            best = score;
            *first = w;
        }
    }
    // (the sum of 2 corners: the mean of an edge, a bit more after the point)
    left = (int)(JO_3D_MIRROR_COLUMN(place[*first]) + JO_3D_MIRROR_COLUMN(place[(*first + 3) & 3]));
    right = (int)(JO_3D_MIRROR_COLUMN(place[(*first + 1) & 3]) + JO_3D_MIRROR_COLUMN(place[(*first + 2) & 3]));
    top = (int)(JO_3D_MIRROR_LINE(place[*first]) + JO_3D_MIRROR_LINE(place[(*first + 1) & 3]));
    bottom = (int)(JO_3D_MIRROR_LINE(place[(*first + 2) & 3]) + JO_3D_MIRROR_LINE(place[(*first + 3) & 3]));
    // The width of a strip nearest to the one of the window, then the strip whose middle is nearest to its middle
    width = JO_ABS(right - left);
    for (JO_ZERO(w); w + 1 < JO_3D_MIRROR_WIDTHS && __jo_3d_mirror_widths[w + 1] <= e->mirror_width &&
         width > JO_3D_MIRROR_EDGE((__jo_3d_mirror_widths[w] + __jo_3d_mirror_widths[w + 1]) / 2); ++w)
        ;
    width = __jo_3d_mirror_widths[w];
    column = JO_3D_MIRROR_PIXEL((left + right) / 2) - width / 2 + __jo_3d_mirror_steps[w] / 2;
    column = JO_CLAMP(column, 0, (int)e->mirror_width - width);
    strip = (int)((unsigned int)(column * __jo_3d_mirror_strips[w]) >> 3);
    // The lines: any, 2 by 2 (an address of the VDP1 is 8 bytes, 2 lines of 8 pixels)
    line = JO_3D_MIRROR_PIXEL(JO_MIN(top, bottom)) & ~1;
    lines = JO_3D_MIRROR_PIXEL(JO_MAX(top, bottom)) + 1 - line;
    lines = JO_CLAMP(lines, JO_3D_MIRROR_LEAST_LINES, JO_3D_MIRROR_MOST_LINES);
    line = JO_CLAMP(line, 0, (int)e->mirror_height - lines) & ~1;
    return (((__jo_sprite_def[e->sprite].adr + e->mirror_address[w] +
              (unsigned int)JO_DIV_BY_16((strip * (int)e->mirror_height + line) * width)) << 16) |
            ((unsigned int)JO_DIV_BY_8(width) << 8) | (unsigned int)lines);
}

/** @brief Write the gouraud table of a polygon of a smooth environment map, in the set of the frame (2 writes of 32 bits: an access
 *  to the VRAM is slow)
 *  @return The table (its address / 8)
 */
static  __jo_force_inline unsigned int      jo_3d_environment_write_table(const jo_3d_polygon_loop * const k, const jo_3d_polygon * const p,
                                                                          const jo_3d_environment * const e, const unsigned int * const colors)
{
    volatile unsigned int                   *table;
    unsigned int                            grda;

    grda = e->smooth_tables + (*(volatile unsigned int *)JO_CACHE_THROUGH(&__jo_3d_clip_table_base) / JO_3D_CLIP_GOURAUD_TABLES) * e->smooth_polygons + (unsigned int)(p - k->state->polygons);
    table = (volatile unsigned int *)(JO_VDP1_VRAM + JO_MULT_BY_8(grda));
    table[0] = (colors[0] << JO_3D_ENVIRONMENT_PAIR_SHIFT) | colors[1];
    table[1] = (colors[2] << JO_3D_ENVIRONMENT_PAIR_SHIFT) | colors[3];
    return (grda);
}

/** @brief The smallest of each component of 2 colors (see jo_3d_environment_spread()): the fields of 10 bits where the first one is
 *  bigger keep their guard bit in the difference */
static  __jo_force_inline unsigned int      jo_3d_environment_smallest(const unsigned int color, const unsigned int most)
{
    unsigned int                            bigger;

    bigger = ((color + JO_3D_ENVIRONMENT_FIELDS(JO_3D_ENVIRONMENT_GUARD)) - most) & JO_3D_ENVIRONMENT_FIELDS(JO_3D_ENVIRONMENT_GUARD);
    bigger -= bigger >> 5;
    return ((most & bigger) | (color & ~bigger));
}

/** @brief Draw a varnished polygon: its texture or its color, plus the color reflected at each of its vertices (its gouraud)
 *  @return false if the command table is full
 */
static __attribute__((noinline)) bool       jo_3d_draw_varnished_polygon(const jo_3d_polygon_loop * const k, const jo_3d_polygon * const p,
                                                                         const jo_3d_polygon_attribute * const a, jo_3d_environment * const e)
{
    jo_3d_polygon_attribute                 shiny;
    unsigned int                            colors[4];
    int                                     i;

    if (!k->state->env_ready)
        jo_3d_environment_axes(k->state, e);
    for (JO_ZERO(i); i < 4; ++i)
        colors[i] = jo_3d_environment_pack(jo_3d_environment_smallest(jo_3d_environment_point_color(k, e, p->vertices[i]), e->varnish[p->vertices[i]]));
    shiny = *a;
    shiny.sort = (unsigned char)(a->sort & ~JO_3D_USE_LIGHT);
    shiny.draw_mode = (unsigned short)(a->draw_mode | JO_VDP1_COLOR_CALC_GOURAUD);
    shiny.gouraud_table = (unsigned short)(jo_3d_environment_write_table(k, p, e, colors) - k->state->ctx->gouraud_offset);
    return (jo_3d_draw_polygon_general(k, p, &shiny));
}

/** @brief Draw a polygon of a smooth environment map: no texture, the color of the environment at each of its vertices
 *  blended by the gouraud shading (the color of the polygon: their mean, the table: each one minus the mean)
 *  @param first The usual polygon (see jo_3d_draw_environment_polygon()): the parameters of jo_3d_emit_part(), JO_NULL: the
 *         general path
 *  @return false if the command table is full
 */
static __attribute__((noinline)) bool       jo_3d_draw_environment_smooth(const jo_3d_polygon_loop * const k, const jo_3d_polygon * const p,
                                                                          const jo_3d_polygon_attribute * const a, jo_3d_environment * const e,
                                                                          const jo_3d_subdivision * const first)
{
    jo_3d_command_word                      *words;
    jo_3d_polygon_attribute                 flat;
    unsigned int                            colors[4];
    unsigned int                            mean;
    unsigned int                            mode;
    unsigned int                            grda;
    unsigned int                            used;
    bool                                    result;
    int                                     i;

    if (!k->state->env_ready)
        jo_3d_environment_axes(k->state, e);
    used = *k->used;
    if (first != JO_NULL)
    {
        // (the usual polygon: its command by jo_3d_emit_part() as if it had a tile, then the words of the texture replaced)
        k->state->ctx->texture_words = e->tile_size;
        result = jo_3d_emit_part(first, &k->vertices[p->vertices[0]], &k->vertices[p->vertices[1]], &k->vertices[p->vertices[2]],
                                 &k->vertices[p->vertices[3]], JO_NULL);
        k->state->ctx->texture_words = 0;
        if (*k->used == used)
            return (result);
    }
    JO_ZERO(mean);
    for (JO_ZERO(i); i < 4; ++i)
    {
        colors[i] = jo_3d_environment_point_color(k, e, p->vertices[i]);
        mean += colors[i];
    }
    mean = JO_DIV_BY_4(mean) & JO_3D_ENVIRONMENT_COMPONENTS;
    for (JO_ZERO(i); i < 4; ++i)
    {
        colors[i] += JO_3D_ENVIRONMENT_BIAS - mean;
        if (((colors[i] ^ JO_3D_ENVIRONMENT_FIELDS(JO_3D_ENVIRONMENT_GUARD)) & JO_3D_ENVIRONMENT_OVER) != 0)
            colors[i] = jo_3d_environment_clamp(colors[i]);
        colors[i] = jo_3d_environment_pack(colors[i]);
    }
    mean = JO_COLOR_SATURN_MSB | jo_3d_environment_pack(mean);
    mode = JO_VDP1_COLOR_MODE_RGB | JO_VDP1_COLOR_CALC_GOURAUD | JO_VDP1_DIRECTION_DRAW_MODE(JO_VDP1_POLYGON) | jo_3d_kept_draw_mode(a, false);
    grda = jo_3d_environment_write_table(k, p, e, colors);
    if (first != JO_NULL)
    {
        words = (jo_3d_command_word *)&k->commands[used];
        words[0] = (unsigned int)JO_VDP1_CMD_POLYGON << 16;
        words[1] = (words[1] & ((unsigned int)JO_VDP1_PRE_CLIPPING_DISABLE << 16)) | (mode << 16) | mean;
        words[2] = 0;
        words[7] = grda << 16;
        return (true);
    }
    flat = *a;
    flat.sort = (unsigned char)(a->sort & ~(JO_3D_USE_TEXTURE | JO_3D_USE_LIGHT | JO_3D_USE_PALETTE));
    flat.texture_id = JO_3D_NO_TEXTURE;
    flat.draw_mode = (unsigned short)mode;
    flat.color = (unsigned short)mean;
    flat.gouraud_table = (unsigned short)(grda - k->state->ctx->gouraud_offset);
    flat.direction = JO_VDP1_DIRECTION_COMMAND(JO_VDP1_POLYGON);
    // (a back face would be drawn with its vertices mirrored, the colors of its table in the wrong order)
    flat.plane = JO_3D_SINGLE_PLANE;
    return (jo_3d_emit_polygon_call(k->state->ctx, &k->vertices[p->vertices[0]], &k->vertices[p->vertices[1]],
                                    &k->vertices[p->vertices[2]], &k->vertices[p->vertices[3]], JO_NULL, p, &flat, k->commands,
                                    k->keys, k->reserved, k->used, k->state->light));
}

/** @brief A polygon with the tile of the environment map upright on the screen (see jo_3d_draw_environment_polygon())
 *  @param k Parameters of the loop
 *  @param p Polygon
 *  @param a Its attribute
 *  @param upright Its copy with the vertices rotated (output)
 *  @return The polygon to draw: p, or upright
 *  @remarks The VDP1 maps the top left corner of the tile on the first vertex and the top edge on the first edge: without
 *  the rotation, the tile turned with the polygon (the reflection of a sphere seen from above, upside down). The first edge is
 *  the one that goes the most to the right on the screen (the polygons are clockwise: the next edges go down then left)
 *  @remarks Not rotated: the polygons with a gouraud table (its colors are in the order of the vertices), the polygons that
 *  are not all projected (behind the near plane, very far outside: their screen positions are not known)
 */
static const jo_3d_polygon                  *jo_3d_environment_upright(const jo_3d_polygon_loop * const k, const jo_3d_polygon * const p,
                                                                       const jo_3d_polygon_attribute * const a, jo_3d_polygon * const upright)
{
    const jo_3d_vertex                      *v[4];
    int                                     x[4];
    int                                     y[4];
    int                                     best;
    int                                     score;
    int                                     first;
    int                                     i;

    if (a->draw_mode & JO_VDP1_COLOR_CALC_GOURAUD)
        return (p);
    for (JO_ZERO(i); i < 4; ++i)
    {
        if (p->vertices[i] >= k->count)
            return (p);
        v[i] = &k->vertices[p->vertices[i]];
        if (v[i]->zc & (JO_3D_CODE_NEAR | JO_3D_CODE_VIEW))
            return (p);
        x[i] = JO_3D_VERTEX_X(v[i]);
        y[i] = JO_3D_VERTEX_Y(v[i]);
    }
    // The edge closest to the direction of the X axis of the screen: dx - |dy| the biggest
    JO_ZERO(first);
    best = (x[1] - x[0]) - JO_ABS(y[1] - y[0]);
    for (i = 1; i < 4; ++i)
    {
        score = (x[(i + 1) & 3] - x[i]) - JO_ABS(y[(i + 1) & 3] - y[i]);
        if (score > best)
        {
            best = score;
            first = i;
        }
    }
    if (first == 0)
        return (p);
    *upright = *p;
    for (JO_ZERO(i); i < 4; ++i)
        upright->vertices[i] = p->vertices[(i + first) & 3];
    return (upright);
}

/** @brief The fields read by jo_3d_emit_part() for the usual polygon of an environment map (see
 *  jo_3d_draw_environment_polygon()), one per CPU, written for each polygon (not on the stack: the stack of the slave CPU is
 *  small) */
static jo_3d_subdivision                    __jo_3d_environment_part[2] __attribute__((aligned(16)));

/** @brief The parameters of jo_3d_emit_part() for a usual polygon of an environment map */
static  __jo_force_inline jo_3d_subdivision *jo_3d_environment_prepare_part(const jo_3d_polygon_loop * const k, const jo_3d_polygon * const p,
                                                                             const jo_3d_polygon_attribute * const a)
{
    jo_3d_subdivision                       *part;

    part = &__jo_3d_environment_part[k->state->ctx->slave ? 1 : 0];
    part->ctx = k->state->ctx;
    part->p = p;
    part->a = a;
    part->commands = k->commands;
    part->keys = k->keys;
    part->reserved = k->reserved;
    part->used = k->used;
    part->light = k->state->light;
    return (part);
}

/** @brief A coordinate of the way from a screen position to another one (packed, see jo_3d_vertex.xy) */
# define JO_3D_WAY_X(FROM, TO)              ((int)(short)(((unsigned int)(TO) >> 16) - ((unsigned int)(FROM) >> 16)))
# define JO_3D_WAY_Y(FROM, TO)              ((int)(short)((unsigned int)(TO) - (unsigned int)(FROM)))

/** @brief How much an edge goes to the right on the screen (see jo_3d_environment_upright()): dx - |dy| */
static  __jo_force_inline int               jo_3d_edge_to_the_right(const int from, const int to)
{
    const int                               dy = JO_3D_WAY_Y(from, to);

    return (JO_3D_WAY_X(from, to) - JO_ABS(dy));
}

/** @brief The first vertex of a polygon on the screen with the tile of the environment map upright (see
 *  jo_3d_environment_upright(): the start of the edge that goes the most to the right)
 *  @param p0 Screen positions of its vertices (packed)
 */
static  __jo_force_inline int               jo_3d_environment_first(const int p0, const int p1, const int p2, const int p3)
{
    int                                     best;
    int                                     score;
    int                                     first;

    JO_ZERO(first);
    best = jo_3d_edge_to_the_right(p0, p1);
    score = jo_3d_edge_to_the_right(p1, p2);
    if (score > best)
    {
        best = score;
        first = 1;
    }
    score = jo_3d_edge_to_the_right(p2, p3);
    if (score > best)
    {
        best = score;
        first = 2;
    }
    score = jo_3d_edge_to_the_right(p3, p0);
    return (score > best ? 3 : first);
}

#ifdef JO_PC
/** @brief What a polygon reflects worked out for each dot by the graphics card, smooth or not
 *  @return false if it can't
 */
static bool                                 jo_3d_environment_shines(const jo_3d_polygon_loop * const k, const jo_3d_polygon * const p)
{
    jo_3d_environment * const               e = &__jo_3d_environments[k->state->ctx->environment];
    const void                              *corners[4];
    int                                     i;

    if (e->tiles <= 0 || !jo_3d_environment_projected(k, p))
        return (false);
    if (!k->state->env_ready)
        jo_3d_environment_axes(k->state, e);
    for (JO_ZERO(i); i < 4; ++i)
        corners[i] = &k->vertices[p->vertices[i]];
    return (__jo_pc_shine(e->key, (unsigned int)(p - k->state->polygons), k->state->env_axes, corners,
                          __jo_sprite_def[e->sprite].adr, e->tiles, e->tile_step, e->tile_size));
}
#endif

/** @brief The key of a usual polygon of an environment map sorted on its nearest or its farthest corner (jo_3d_emit_part() sorts on the
 *  center)
 *  @return true if the key is set (ctx->forced_key, -1 to put back after the polygon)
 */
static  __jo_force_inline bool              jo_3d_environment_sort(jo_3d_cpu_context * const ctx, jo_3d_vertex * const v[4],
                                                                   const jo_3d_polygon_attribute * const a)
{
    if (ctx->forced_key >= 0 || (a->sort & JO_3D_SORT_MASK) == JO_3D_SORT_CENTER)
        return (false);
    jo_3d_set_forced_key(ctx, v, a);
    return (ctx->forced_key >= 0);
}

/** @brief Draw one polygon with the tile of the environment map (see __jo_3d_environment_polygon())
 *  @param k Parameters of the loop
 *  @param p Polygon
 *  @param a Its attribute (textured by the tiles of the environment map)
 *  @return false if the command table is full (or an index is invalid)
 */
static bool                                 jo_3d_draw_environment_polygon(const jo_3d_polygon_loop * const k, const jo_3d_polygon * const p,
                                                                           const jo_3d_polygon_attribute * const a)
{
    jo_3d_cpu_context                       *ctx;
    jo_3d_subdivision                       *part;
    jo_3d_polygon                           upright;
    jo_3d_vertex                            *v[4];
    int                                     first;
    bool                                    result;
    bool                                    own_key;
    bool                                    fast;

    ctx = k->state->ctx;
    fast = false;
    JO_ZERO(first);
    // A polygon that would not be drawn: skipped before its tile (the back faces of a closed mesh, half of its polygons: the
    // tile, the upright vertices and the general path cost about 3 times the drawing of the front faces in the environment
    // mapping demo). Back face: both of its triangles face away, for both of its diagonals (the vertices of the upright copy
    // are rotated: the general path splits it along one or the other)
    if (a->plane == JO_3D_SINGLE_PLANE && !ctx->mirror && p->vertices[0] < k->count && p->vertices[1] < k->count &&
        p->vertices[2] < k->count && p->vertices[3] < k->count)
    {
        int                                 p0;
        int                                 p1;
        int                                 p2;
        int                                 p3;
        int                                 cross;
        int                                 tri;

        v[0] = &k->vertices[p->vertices[0]];
        v[1] = &k->vertices[p->vertices[1]];
        v[2] = &k->vertices[p->vertices[2]];
        v[3] = &k->vertices[p->vertices[3]];
        if ((v[0]->zc & v[1]->zc & v[2]->zc & v[3]->zc) & (JO_3D_CODE_SCREEN | JO_3D_CODE_NEAR))
            return (true);
        if (((v[0]->zc | v[1]->zc | v[2]->zc | v[3]->zc) & JO_3D_CODE_MASK) == 0)
        {
            p0 = v[0]->xy;
            p1 = v[1]->xy;
            p2 = v[2]->xy;
            p3 = v[3]->xy;
            // (the cross product of the diagonals: the sum of the areas x 2 of the triangles of either diagonal, clockwise,
            // front, positive; then the triangles 0 1 2 and 1 2 3: the others are the sum minus them)
            cross = JO_3D_WAY_X(p0, p2) * JO_3D_WAY_Y(p1, p3) - JO_3D_WAY_X(p1, p3) * JO_3D_WAY_Y(p0, p2);
            if (cross < 0)
            {
                tri = JO_3D_WAY_X(p0, p1) * JO_3D_WAY_Y(p0, p2) - JO_3D_WAY_Y(p0, p1) * JO_3D_WAY_X(p0, p2);
                if (tri < 0 && cross - tri < 0)
                {
                    tri = JO_3D_WAY_X(p1, p2) * JO_3D_WAY_Y(p1, p3) - JO_3D_WAY_Y(p1, p2) * JO_3D_WAY_X(p1, p3);
                    if (tri < 0 && cross - tri < 0)
                        return (true);
                }
            }
            // The usual polygon: on the screen, one plane, not lit, not sorted with the previous one, a texture without tiles and smaller
            // copies (see jo_3d_subdivision.fast; jo_3d_draw_polygon_general(): not drawn in parts, not a thin line)
            fast = k->clip_mode == 0 && ctx->front_shift < 0 && !jo_3d_is_lit(a) && !(__jo_3d_texture_flags[a->texture_id] & JO_3D_TEXTURE_HAS_TILES) &&
                   __jo_sprite_mean_color[a->texture_id] == 0 && (a->sort & JO_3D_SORT_MASK) != JO_3D_SORT_PREVIOUS;
            // (the tile kept upright on the screen, see jo_3d_environment_upright())
            if (!(a->draw_mode & JO_VDP1_COLOR_CALC_GOURAUD))
                first = jo_3d_environment_first(p0, p1, p2, p3);
        }
    }
    // Not a polygon of the environment map: its own texture, varnished or not
    if (!(a->sort & JO_3D_USE_TEXTURE) || a->texture_id != __jo_3d_environments[ctx->environment].sprite)
    {
        jo_3d_environment * const           e = &__jo_3d_environments[ctx->environment];

        if (e->varnish != JO_NULL && e->point_normals != JO_NULL && ((const unsigned char *)(e->varnish + e->point_count))[p - k->state->polygons] != 0)
            return (jo_3d_draw_varnished_polygon(k, p, a, e));
        return (jo_3d_draw_polygon_general(k, p, a));
    }
    // Smooth: the colors of the environment at the vertices (all projected: the gouraud colors of the parts of a polygon
    // clipped by the near plane are not known)
#ifdef JO_PC
    if (!jo_3d_environment_shines(k, p))
#endif
    if (__jo_3d_environments[ctx->environment].point_normals != JO_NULL &&
        (unsigned int)(p - k->state->polygons) < __jo_3d_environments[ctx->environment].smooth_polygons && jo_3d_environment_projected(k, p))
    {
#ifdef JO_COMPILE_WITH_3D_FOG_SUPPORT
        fast = fast && !ctx->fog->enabled;
#endif
        if (fast && *k->used < k->reserved && ctx->sliver_color == 0)
        {
            if (JO_MIN(JO_MIN(v[0]->zc, v[1]->zc), JO_MIN(v[2]->zc, v[3]->zc)) > k->zlimit)
                return (true);
            own_key = jo_3d_environment_sort(ctx, v, a);
            result = jo_3d_draw_environment_smooth(k, p, a, &__jo_3d_environments[ctx->environment], jo_3d_environment_prepare_part(k, p, a));
            if (own_key)
                ctx->forced_key = -1;
            return (result);
        }
        return (jo_3d_draw_environment_smooth(k, p, a, &__jo_3d_environments[ctx->environment], JO_NULL));
    }
    if (__jo_3d_environments[ctx->environment].mirror_width != 0)
    {
        int                                 i;

        ctx->texture_words = jo_3d_mirror_window(k, &__jo_3d_environments[ctx->environment], p, &first);
        upright = *p;
        for (JO_ZERO(i); i < 4; ++i)
            upright.vertices[i] = p->vertices[(i + first) & 3];
        if (!fast)
        {
            result = jo_3d_draw_polygon_general(k, &upright, a);
            ctx->texture_words = 0;
            return (result);
        }
    }
    else
        ctx->texture_words = jo_3d_environment_tile(k->state, p);
    // The tile kept upright on the screen (a reflection doesn't turn with the polygon): its vertices rotated
    if (!fast)
        result = jo_3d_draw_polygon_general(k, jo_3d_environment_upright(k, p, a, &upright), a);
    else
    {
        // The usual polygon: the test of jo_3d_draw_polygon_general() left (too far), then the command of jo_3d_emit_part(),
        // the same command as jo_3d_emit_polygon_call() without the general path and its 13 arguments (about 9 microseconds
        // less per polygon, Mednafen)
        if (JO_MIN(JO_MIN(v[0]->zc, v[1]->zc), JO_MIN(v[2]->zc, v[3]->zc)) > k->zlimit)
            result = true;
        else
        {
#ifdef JO_TEST_PATH_COUNTS
            // (see jo_3d_draw_polygon_general(): drawn as one polygon, no tiles)
            JO_SUB_REASON(7);
            ++__jo_3d_path_counts[ctx->slave ? 4 : 0][0];
            if (!ctx->slave)
                ++__jo_3d_path_reasons[__jo_3d_sub_reason & 7];
#endif
            part = jo_3d_environment_prepare_part(k, p, a);
            own_key = jo_3d_environment_sort(ctx, v, a);
            result = jo_3d_emit_part(part, v[first], v[(first + 1) & 3], v[(first + 2) & 3], v[(first + 3) & 3], JO_NULL);
            if (own_key)
                ctx->forced_key = -1;
        }
    }
    ctx->texture_words = 0;
    __jo_pc_shine_end();
    return (result);
}

jo_fixed                                    __jo_3d_previous_key(const jo_3d_polygon_loop * const k,
                                                                 const jo_3d_polygon_attribute * const a);

/** @brief Draw one polygon: see __jo_3d_draw_polygon_slow(), its key ready */
static  __jo_force_inline bool              jo_3d_draw_polygon_with_key(const jo_3d_polygon_loop * const k, const jo_3d_polygon * const p,
                                                                        const jo_3d_polygon_attribute * const a)
{
    jo_3d_cpu_context                       *ctx;

    ctx = k->state->ctx;
    // (the grid of the light of the polygon before forgotten, see jo_3d_light_detail_level())
    ctx->light_detail = JO_NULL;
    ctx->light_parts = false;
    ctx->light_whole = false;
    // (an environment map: after jo_3d_set_mesh_environment(), see __jo_3d_environment_polygon)
    if (ctx->environment < 0 || __jo_3d_environment_polygon == JO_NULL)
        return (jo_3d_draw_polygon_general(k, p, a));
    return (__jo_3d_environment_polygon(k, p, a));
}

/** @brief Draw one polygon sorted with the previous one (not inlined: no stack frame for the others) */
static bool __attribute__((noinline))       jo_3d_draw_polygon_with_previous_key(const jo_3d_polygon_loop * const k, const jo_3d_polygon * const p,
                                                                                 const jo_3d_polygon_attribute * const a)
{
    __jo_3d_previous_key(k, a);
    return (jo_3d_draw_polygon_with_key(k, p, a));
}

/** @brief Draw one polygon: the general case (see __jo_3d_polygon_loop()), or with the tile of the environment map
 *  @param k Parameters of the loop
 *  @param p Polygon
 *  @param a Its attribute
 *  @return false if the command table is full (or an index is invalid)
 *  @remarks Called by the assembly loop: not static (not inlined, kept by the link time optimization)
 */
bool __attribute__((noinline, used, externally_visible)) __jo_3d_draw_polygon_slow(const jo_3d_polygon_loop * const k, const jo_3d_polygon * const p,
                                                                      const jo_3d_polygon_attribute * const a)
{
    if ((a->sort & JO_3D_SORT_MASK) == JO_3D_SORT_PREVIOUS)
        return (jo_3d_draw_polygon_with_previous_key(k, p, a));
    return (jo_3d_draw_polygon_with_key(k, p, a));
}

/** @brief The polygon of an attribute of the range of the assembly loop (the loop walks the vertex indexes, in the polygons
 *  or apart, see jo_3d_set_polygon_indexes())
 *  @param k Parameters of the loop
 *  @param a The attribute
 *  @return Its polygon
 */
static  __jo_force_inline const jo_3d_polygon *jo_3d_loop_polygon(const jo_3d_polygon_loop * const k, const jo_3d_polygon_attribute * const a)
{
    return (k->polygons + (a - k->attributes));
}

/** @brief Sort key of a polygon from its 4 depths
 *  @param k Parameters of the loop
 *  @param p The polygon
 *  @param sort JO_3D_SORT_MIN, JO_3D_SORT_MAX, else its center
 *  @param drawn The key kept when it is one of this polygon (between its nearest and its farthest corners: drawn in parts, its
 *  key is the one of its nearest corner), JO_3D_NO_PREVIOUS_KEY: none
 */
static jo_fixed                             jo_3d_key_of_polygon(const jo_3d_polygon_loop * const k, const jo_3d_polygon * const p,
                                                                 const int sort, const jo_fixed drawn)
{
    const jo_fixed                          near_z = *k->state->ctx->near_z;
    jo_fixed                                nearest;
    jo_fixed                                farthest;
    jo_fixed                                center;
    jo_fixed                                z;
    int                                     i;

    nearest = JO_FIXED_MAX;
    farthest = near_z;
    JO_ZERO(center);
    for (JO_ZERO(i); i < 4; ++i)
    {
        if (p->vertices[i] >= k->count)
            return (JO_MAX(near_z, drawn));
        z = JO_3D_VERTEX_Z(&k->vertices[p->vertices[i]]);
        nearest = JO_MIN(nearest, z);
        farthest = JO_MAX(farthest, z);
        center += JO_DIV_BY_4(z);
    }
    nearest = JO_MAX(nearest, near_z);
    // (1 unit: the corners cut by the edges of the screen are rounded)
    if (drawn >= nearest - JO_FIXED_1 && drawn <= farthest + JO_FIXED_1)
        return (drawn);
    if (sort == JO_3D_SORT_MIN)
        return (nearest);
    return (sort == JO_3D_SORT_MAX ? farthest : JO_MAX(near_z, center & ~JO_3D_CODE_MASK));
}

/** @brief Sort key of a polygon sorted with the previous one (JO_3D_SORT_PREVIOUS): the key of the polygon before it, drawn or
 *  not. A polygon out of the screen or seen from its back is dropped before its key: the next one took the key of the last
 *  polygon drawn, of any object (a floor drawn over the whole scene). Its depths are known (all the vertices are transformed),
 *  its key is found here: nothing more to do for the other polygons
 *  @param k Parameters of the loop
 *  @param a The attribute of the polygon
 *  @return The key. The polygons of the range before it all sorted with the previous one: the key of the object drawn before,
 *  the center of this polygon when that one was not drawn
 *  @remarks Called by the assembly loop: not static (not inlined, kept by the link time optimization)
 */
jo_fixed __attribute__((noinline, used, externally_visible)) __jo_3d_previous_key(const jo_3d_polygon_loop * const k,
                                                                                  const jo_3d_polygon_attribute * const a)
{
    jo_3d_cpu_context                       *ctx;
    const jo_3d_polygon_attribute           *last;
    const jo_3d_polygon_attribute           *before;
    int                                     sort;

    ctx = k->state->ctx;
    last = ctx->previous_attribute;
    ctx->previous_attribute = a;
    // (the last one sorted here: the key of the CPU is still the right one. The polygon itself: its next parts)
    for (before = a; before != last; )
    {
        if (before == k->attributes)
        {
            if (ctx->previous_polygon_z == JO_3D_NO_PREVIOUS_KEY)
                ctx->previous_polygon_z = jo_3d_key_of_polygon(k, jo_3d_loop_polygon(k, a), JO_3D_SORT_CENTER, JO_3D_NO_PREVIOUS_KEY);
            break;
        }
        --before;
        sort = before->sort & JO_3D_SORT_MASK;
        if (sort != JO_3D_SORT_PREVIOUS)
        {
            ctx->previous_polygon_z = jo_3d_key_of_polygon(k, jo_3d_loop_polygon(k, before), sort, ctx->previous_polygon_z);
            break;
        }
    }
    return (ctx->previous_polygon_z);
}

/** @brief Draw one polygon of the assembly loop by the slow path (see __jo_3d_draw_polygon_slow())
 *  @param k Parameters of the loop
 *  @param a Its attribute
 *  @return false if the command table is full (or an index is invalid)
 *  @remarks Called by the assembly loop: not static (not inlined, kept by the link time optimization)
 */
bool __attribute__((noinline, used, externally_visible)) __jo_3d_loop_polygon_slow(const jo_3d_polygon_loop * const k,
                                                                                   const jo_3d_polygon_attribute * const a)
{
    return (__jo_3d_draw_polygon_slow(k, jo_3d_loop_polygon(k, a), a));
}

/** @brief Check if a polygon of the assembly loop over a corner of the screen does not touch it (see jo_3d_misses_screen())
 *  @param v Its 4 vertices
 *  @param k Parameters of the loop
 *  @remarks Called by the assembly loop: not static (not inlined, kept by the link time optimization)
 */
bool __attribute__((noinline, used, externally_visible)) __jo_3d_loop_misses_screen(jo_3d_vertex * const v[4],
                                                                                    const jo_3d_polygon_loop * const k)
{
    return (jo_3d_misses_screen(v, k->state->right, k->state->bottom));
}

/** @brief What __jo_3d_loop_parts() did with a polygon: nothing (the loop draws it as one polygon), nothing (the slow path
 *  draws it), or drawn in parts */
# define JO_3D_LOOP_PARTS_NONE              (0)
# define JO_3D_LOOP_PARTS_SLOW              (1)
# define JO_3D_LOOP_PARTS_DRAWN             (2)
_Static_assert(JO_3D_LOOP_PARTS_NONE == 0 && JO_3D_LOOP_PARTS_SLOW == 1, "__jo_3d_polygon_loop: JO_3D_LOOP_PARTS_xxx");

/** @brief Parts per side and points per side of jo_3d_emit_quick_parts() */
# define JO_3D_QUICK_PARTS                  (2)
# define JO_3D_QUICK_POINTS                 (JO_3D_QUICK_PARTS + 1)

/** @brief Draw a textured polygon on the screen or partly out of it in 2 x 2 parts: the points, the tiles and the commands of
 *  jo_3d_emit_subdivided_polygon() for this case alone (no clipping, no part cut again), in a quarter of its code. A polygon cut
 *  went through more code than the cache of the CPU holds (4 KB): all of it loaded again for each one, and the polygon loop
 *  after it
 *  @param v Its 4 vertices (projected: on the screen or in its guard band)
 *  @remarks The first and the last rows of points: the points of their edge, the corners of the polygon as they are
 *  @return JO_3D_LOOP_PARTS_DRAWN, or JO_3D_LOOP_PARTS_SLOW with nothing drawn: a part needs jo_3d_emit_subdivided_polygon()
 *  (cut again, out of the screen) or the command table is full
 */
static __attribute__((noinline)) int        jo_3d_emit_quick_parts(const jo_3d_polygon_loop * const k, const jo_3d_polygon * const p,
                                                                   const jo_3d_polygon_attribute * const a, jo_3d_vertex * const v[4])
{
    jo_3d_vertex                            grid[JO_3D_QUICK_POINTS][JO_3D_QUICK_POINTS];
    jo_fixed                                grid_view[JO_3D_QUICK_POINTS][JO_3D_QUICK_POINTS][3];
    unsigned short                          colors[JO_3D_QUICK_POINTS][JO_3D_QUICK_POINTS];
    jo_fixed                                view[4][3];
    jo_3d_cut_view                          cut;
    bool                                    own_keys;
    unsigned short                          table[4];
    unsigned short                          part_colors[4];
    jo_3d_vertex                            *corners[4];
    jo_3d_subdivision                       s;
    const jo_3d_draw_state                  *state;
    const jo_texture_definition             *texture;
    jo_3d_cpu_context                       *ctx;
    unsigned int                            any;
    unsigned char                           parts[JO_3D_QUICK_PARTS * JO_3D_QUICK_PARTS];
    int                                     visible;
    int                                     m;
    bool                                    gouraud;
    bool                                    flat;
    bool                                    result;
    int                                     guard;
    int                                     th;
    int                                     first;
    int                                     i;
    int                                     j;
    int                                     c;

    state = k->state;
    ctx = state->ctx;
    jo_3d_ready_clip_context(ctx, state->w, state->right, state->bottom, state->clip);
    for (JO_ZERO(i); i < 4; ++i)
        jo_3d_vertex_view(ctx, v[i], state->w, state->clip->inverse_pd, view[i]);
    s.mirrored = jo_3d_view_back_face(ctx, (const jo_fixed (*)[3])view);
    if (s.mirrored && a->plane == JO_3D_SINGLE_PLANE)
        return (JO_3D_LOOP_PARTS_DRAWN);
    gouraud = (a->draw_mode & JO_VDP1_COLOR_CALC_GOURAUD) != 0;
    if (gouraud)
        jo_3d_read_gouraud_table((unsigned short)(a->gouraud_table + ctx->gouraud_offset), table);
    flat = !gouraud || (table[0] == table[1] && table[0] == table[2] && table[0] == table[3]);
    guard = jo_3d_texture_guard_band(ctx);
    JO_ZERO(any);
    jo_3d_set_cut_view(&cut, ctx, jo_3d_tiles_of(a->texture_id), state->w, state->near_z, state->right, state->bottom);
    for (JO_ZERO(i); i < 4; ++i)
    {
        static const unsigned char          rows[4] = {0, 0, JO_3D_QUICK_PARTS, JO_3D_QUICK_PARTS};
        static const unsigned char          columns[4] = {0, JO_3D_QUICK_PARTS, JO_3D_QUICK_PARTS, 0};

        for (JO_ZERO(c); c < 3; ++c)
            grid_view[rows[i]][columns[i]][c] = view[i][c];
        jo_3d_copy_texture_vertex(&grid[rows[i]][columns[i]], v[i], state->right, state->bottom, guard);
    }
    for (JO_ZERO(i); i <= JO_3D_QUICK_PARTS; i += JO_3D_QUICK_PARTS)
        jo_3d_cut_middle(&cut, grid_view[1][i], &grid[1][i], grid_view[0][i], grid_view[JO_3D_QUICK_PARTS][i], &grid[0][i], &grid[JO_3D_QUICK_PARTS][i]);
    for (JO_ZERO(j); j <= JO_3D_QUICK_PARTS; ++j)
    {
        jo_3d_cut_middle(&cut, grid_view[j][1], &grid[j][1], grid_view[j][0], grid_view[j][JO_3D_QUICK_PARTS], &grid[j][0], &grid[j][JO_3D_QUICK_PARTS]);
        if (gouraud)
            jo_3d_subdivision_row_colors(colors[j], table, flat, JO_FIXED_1 / JO_3D_QUICK_PARTS * j, JO_FIXED_1 / JO_3D_QUICK_PARTS,
                                         JO_3D_QUICK_PARTS, j);
        for (JO_ZERO(i); i <= JO_3D_QUICK_PARTS; ++i)
            any |= (unsigned int)grid[j][i].zc;
    }
    if (any & (JO_3D_CODE_NEAR | JO_3D_CODE_GUARD | JO_3D_CODE_VIEW))
        return (JO_3D_LOOP_PARTS_SLOW);
    s.ctx = ctx;
    s.near_z = state->near_z;
    s.w = state->w;
    s.right = state->right;
    s.bottom = state->bottom;
    s.p = p;
    s.a = a;
    s.tiles = jo_3d_tiles_of(a->texture_id);
    s.triangle = false;
    s.commands = k->commands;
    s.keys = k->keys;
    s.reserved = k->reserved;
    s.used = k->used;
    s.light = state->light;
    s.context = state->clip;
    // (a part that the perspective still distorts is cut again, a big part partly out of the screen is cut where it leaves it:
    // jo_3d_emit_subdivided_polygon(), nothing drawn here; a part out of the screen is not drawn)
    JO_ZERO(visible);
    for (JO_ZERO(j); j < JO_3D_QUICK_PARTS; ++j)
        for (JO_ZERO(i); i < JO_3D_QUICK_PARTS; ++i)
        {
            corners[0] = &grid[j][i];
            corners[1] = &grid[j][i + 1];
            corners[2] = &grid[j + 1][i + 1];
            corners[3] = &grid[j + 1][i];
            if (corners[0]->zc & corners[1]->zc & corners[2]->zc & corners[3]->zc & JO_3D_CODE_SCREEN)
                continue;
            any = (unsigned int)(corners[0]->zc | corners[1]->zc | corners[2]->zc | corners[3]->zc) & JO_3D_CODE_MASK;
            if (((any & JO_3D_CODE_SCREEN) && jo_3d_part_is_big(corners)) ||
                jo_3d_fine_part(&s, corners, JO_3D_TILE_LEVEL_COUNT(s.tiles) <= JO_3D_TILE_LEVELS) != JO_3D_PART_WHOLE)
                return (JO_3D_LOOP_PARTS_SLOW);
            parts[visible++] = (unsigned char)(j * JO_3D_QUICK_PARTS + i);
        }
    jo_profile_begin(JO_PROFILE_3D_CLIP);
    jo_3d_set_forced_key(ctx, v, a);
    own_keys = ctx->forced_key < 0;
    if (own_keys && jo_3d_sort_parts(v, s.tiles, JO_3D_QUICK_PARTS) == 0)
    {
        ctx->forced_key = jo_3d_center_key(v[0]->zc, v[1]->zc, v[2]->zc, v[3]->zc);
        own_keys = false;
    }
    s.fast = !ctx->mirror && ctx->front_shift < 0 && a->plane == JO_3D_SINGLE_PLANE && (a->sort & JO_3D_USE_TEXTURE) && !jo_3d_is_lit(a) &&
             (ctx->forced_key >= 0 || (a->sort & JO_3D_SORT_MASK) == JO_3D_SORT_CENTER);
    s.flip_x = s.mirrored != ((a->direction & JO_VDP1_H_FLIP) != 0);
    s.flip_y = (a->direction & (JO_VDP1_DIRECTION_FLIP_MASK & ~JO_VDP1_H_FLIP)) != 0;
    texture = jo_3d_tile_level(s.tiles, 0, &th, &first);
    s.tile_step[0] = (unsigned int)JO_DIV_BY_8(th * jo_3d_tile_line_bytes(texture)) << 16;
    s.tile_words[0] = (((unsigned int)texture->adr << 16) | ((unsigned int)JO_DIV_BY_8(texture->width) << 8) | (unsigned int)th) +
                      (unsigned int)first * s.tile_step[0];
    result = true;
    for (JO_ZERO(m); m < visible && result; ++m)
    {
        j = parts[m] / JO_3D_QUICK_PARTS;
        i = parts[m] % JO_3D_QUICK_PARTS;
        corners[0] = &grid[j][i];
        corners[1] = &grid[j][i + 1];
        corners[2] = &grid[j + 1][i + 1];
        corners[3] = &grid[j + 1][i];
        if (gouraud)
        {
            part_colors[0] = colors[j][i];
            part_colors[1] = colors[j][i + 1];
            part_colors[2] = colors[j + 1][i + 1];
            part_colors[3] = colors[j + 1][i];
        }
        ctx->texture_words = s.tile_words[0] + (unsigned int)((s.flip_y ? JO_3D_QUICK_PARTS - 1 - j : j) * JO_3D_QUICK_PARTS +
                                                              (s.flip_x ? JO_3D_QUICK_PARTS - 1 - i : i)) * s.tile_step[0];
        result = s.fast ? jo_3d_emit_part(&s, corners[0], corners[1], corners[2], corners[3], gouraud ? part_colors : JO_NULL) :
                 jo_3d_emit_polygon_call(ctx, corners[0], corners[1], corners[2], corners[3], gouraud ? part_colors : JO_NULL, p, a,
                                         k->commands, k->keys, k->reserved, k->used, state->light);
        ctx->texture_words = 0;
    }
    if (own_keys)
        ctx->previous_polygon_z = JO_MAX(*ctx->near_z, JO_MIN(JO_MIN(v[0]->zc, v[1]->zc), JO_MIN(v[2]->zc, v[3]->zc)) & ~JO_3D_CODE_MASK);
    ctx->forced_key = -1;
    jo_profile_end(JO_PROFILE_3D_CLIP);
    return (result ? JO_3D_LOOP_PARTS_DRAWN : JO_3D_LOOP_PARTS_SLOW);
}

/** @brief Check if the parts of a polygon drawn in JO_3D_QUICK_PARTS x JO_3D_QUICK_PARTS parts can be big on the screen (see
 *  jo_3d_part_is_big()): its own size over as many times JO_3D_CROP_EXTENT */
static  __jo_force_inline bool              jo_3d_quick_parts_are_big(jo_3d_vertex * const v[4])
{
    int                                     xmin;
    int                                     xmax;
    int                                     ymin;
    int                                     ymax;
    int                                     i;

    xmin = xmax = JO_3D_VERTEX_X(v[0]);
    ymin = ymax = JO_3D_VERTEX_Y(v[0]);
    for (i = 1; i < 4; ++i)
    {
        xmin = JO_MIN(xmin, JO_3D_VERTEX_X(v[i]));
        xmax = JO_MAX(xmax, JO_3D_VERTEX_X(v[i]));
        ymin = JO_MIN(ymin, JO_3D_VERTEX_Y(v[i]));
        ymax = JO_MAX(ymax, JO_3D_VERTEX_Y(v[i]));
    }
    return (JO_MAX(xmax - xmin, ymax - ymin) >= JO_3D_QUICK_PARTS * JO_3D_CROP_EXTENT);
}

/** @brief A textured polygon with tiles over the bound of the assembly loop (its box on the screen and all its depths): the
 *  test of its 4 edges (see jo_3d_subdivision_level()) and its parts without the slow path, for a polygon on the screen or
 *  partly out of it
 *  @param k Parameters of the loop
 *  @param a Its attribute
 *  @return JO_3D_LOOP_PARTS_NONE: not cut, the loop draws it as one polygon; JO_3D_LOOP_PARTS_SLOW: the slow path draws it
 *  (through the near plane, far out of the screen, half transparent and partly out of it, cut in more parts...);
 *  JO_3D_LOOP_PARTS_DRAWN: drawn in parts, or out of the rectangle of a clipped window (not drawn)
 *  @remarks Called by the assembly loop: not static (not inlined, kept by the link time optimization)
 */
int __attribute__((noinline, used, externally_visible)) __jo_3d_loop_parts(const jo_3d_polygon_loop * const k,
                                                                          const jo_3d_polygon_attribute * const a)
{
    const jo_3d_texture_tiles               *tiles;
    const jo_3d_polygon                     *p;
    jo_3d_cpu_context                       *ctx;
    jo_3d_vertex                            *v[4];
    unsigned int                            any;
    jo_fixed                                zmin;
    int                                     level;
    int                                     i;

    tiles = __jo_3d_tiles[a->texture_id];
    ctx = k->state->ctx;
    if (tiles == JO_NULL || JO_3D_TILE_LEVEL_COUNT(tiles) == 0 || tiles->cell != 0 ||
        (a->sort & JO_3D_SORT_MASK) == JO_3D_SORT_PREVIOUS || ctx->environment >= 0 || ctx->texture_words != 0)
        return (JO_3D_LOOP_PARTS_SLOW);
    p = jo_3d_loop_polygon(k, a);
    for (JO_ZERO(i); i < 4; ++i)
    {
        if (p->vertices[i] >= k->count)
            return (JO_3D_LOOP_PARTS_SLOW);
        v[i] = &k->vertices[p->vertices[i]];
    }
    zmin = JO_MIN(JO_MIN(v[0]->zc, v[1]->zc), JO_MIN(v[2]->zc, v[3]->zc));
    any = (unsigned int)(v[0]->zc | v[1]->zc | v[2]->zc | v[3]->zc);
    if ((any & (JO_3D_CODE_NEAR | JO_3D_CODE_GUARD | JO_3D_CODE_VIEW)) || (v[0]->zc & v[1]->zc & v[2]->zc & v[3]->zc & JO_3D_CODE_SCREEN) ||
        ((any & JO_3D_CODE_SCREEN) && (a->draw_mode & JO_VDP1_COLOR_CALC_HALF_TRANSPARENT) == JO_VDP1_COLOR_CALC_HALF_TRANSPARENT) ||
        v[3] == v[2] || zmin > k->zlimit ||
        *(volatile bool *)JO_CACHE_THROUGH(&__jo_3d_fewer_parts) || *(volatile bool *)JO_CACHE_THROUGH(&__jo_3d_whole_polygons))
        return (JO_3D_LOOP_PARTS_SLOW);
    if (k->clip_mode != 0 && jo_3d_is_outside_window(v, k->state->w))
        return (JO_3D_LOOP_PARTS_DRAWN);
    // (as the slow path before a polygon: the grid of the light of the polygon before forgotten, the tiles kept by their cache)
    ctx->light_detail = JO_NULL;
    ctx->light_parts = false;
    ctx->light_whole = false;
    if (tiles->levels & JO_3D_TILES_CACHED)
        *(volatile unsigned char *)JO_CACHE_THROUGH(&((jo_3d_texture_tiles *)tiles)->used) = __jo_3d_tile_frame;
    if (tiles->depth != 0 && (zmin & ~(jo_fixed)JO_3D_CODE_MASK) > tiles->depth)
        return (JO_3D_LOOP_PARTS_NONE);
    level = jo_3d_quad_level(v, jo_3d_cut_limit(tiles),
                             JO_3D_TILE_LEVEL_COUNT(tiles) >= JO_3D_TILE_LEVELS ? JO_3D_SUBDIVISION_PARTS : JO_3D_QUICK_PARTS);
    if (level == 0 || jo_3d_subdivision_spent(ctx, *k->used, v))
        return (JO_3D_LOOP_PARTS_NONE);
    if (level != JO_3D_QUICK_PARTS)
        return (JO_3D_LOOP_PARTS_SLOW);
    // (partly out of the screen, its parts big: cut where they leave the screen by the slow path, see JO_3D_CROP_EXTENT; their
    // points are not computed here for nothing)
    if ((any & JO_3D_CODE_SCREEN) && jo_3d_quick_parts_are_big(v))
        return (JO_3D_LOOP_PARTS_SLOW);
    return (jo_3d_emit_quick_parts(k, p, a, v));
}

/** @brief Light the command of a polygon written by the assembly loop (as jo_3d_emit_polygon() does after the command)
 *  @param k Parameters of the loop
 *  @param cmd The command
 *  @param a The attribute of the polygon (JO_3D_USE_LIGHT)
 *  @remarks Called by the assembly loop: not static (not inlined, kept by the link time optimization)
 */
void __attribute__((noinline, used, externally_visible)) __jo_3d_light_command(const jo_3d_polygon_loop * const k, jo_vdp1_command * const cmd,
                                                                  const jo_3d_polygon_attribute * const a)
{
    if (!jo_3d_is_lit(a))
        return;
    jo_profile_begin(JO_PROFILE_3D_LIGHT);
    jo_3d_apply_light(cmd, k->state->light, jo_3d_loop_polygon(k, a), a);
    jo_profile_end(JO_PROFILE_3D_LIGHT);
}

/** @brief Prepare the light of the object drawn by the assembly loop: at its first lit polygon, which the loop then lights
 *  itself as the next ones (the C function lit it: __jo_3d_light_command(), about 10 microseconds per lit object)
 *  @param context The light of the object (not ready)
 *  @remarks Called by the assembly loop: not static (not inlined, kept by the link time optimization)
 */
void __attribute__((noinline, used, externally_visible)) __jo_3d_loop_prepare_light(jo_3d_light_context * const context)
{
    jo_profile_begin(JO_PROFILE_3D_LIGHT);
    jo_3d_prepare_light(context, context->matrix);
    jo_profile_end(JO_PROFILE_3D_LIGHT);
}

/** @brief The light of the object of the polygon loop, asked by its first lit texture of the fast path: prepared if it is
 *  not, then jo_3d_polygon_loop.lit says how its polygons are lit (never 0 after this call) */
JO_3D_HOT_CODE(04) void __attribute__((noinline, used, externally_visible)) __jo_3d_loop_lit(jo_3d_polygon_loop * const k)
{
    jo_3d_light_context                     *context;

    context = k->light;
    if (!context->ready)
    {
        jo_profile_begin(JO_PROFILE_3D_LIGHT);
        jo_3d_prepare_light_of_rotation(context);
        jo_profile_end(JO_PROFILE_3D_LIGHT);
    }
    if (!context->uniform_scale || k->hires)
        k->lit = JO_3D_LIT_GENERAL;
    else
        k->lit = context->inverse_scale == JO_FIXED_1 ? JO_3D_LIT_UNIT_SCALE : JO_3D_LIT_SIMPLE;
}

/** @brief Loop of the polygons of a range (assembly, see above)
 *  @param k Parameters (k->end: the end of the indexes, k->index_stride: the bytes from a polygon to the next one)
 *  @param indexes The 4 vertex indexes of the first polygon (in the polygon, or apart: see jo_3d_set_polygon_indexes())
 *  @param a Its attribute
 *  @return false if the command table is full
 */
extern bool                                 __jo_3d_polygon_loop(const jo_3d_polygon_loop * const k, const void *indexes,
                                                                 const jo_3d_polygon_attribute *a);

#ifdef JO_PC
# define JO_PC_3D_POLYGONS
# include "pc/pc_3d_loops.h"
# undef JO_PC_3D_POLYGONS
#else
__asm__(
     /* JO3DMIPABSMAX: acc = max(acc, |r0|). JO3DMIPEDGE: the longest of |dx| and |dy| of the edge p q in acc (r0, r3 used).
        (the names of the macros of gas ignore the case: not the name of an instruction) */
"    .macro JO3DMIPABSMAX acc\n"
"    cmp/pz r0\n"
"    bt 30f\n"
"    neg r0, r0\n"
"30: cmp/gt \\acc, r0\n"
"    bf 31f\n"
"    mov r0, \\acc\n"
"31:\n"
"    .endm\n"
"    .macro JO3DMIPEDGE p, q, acc, first=0\n"
"    .if \\first\n"
"    mov \\q, \\acc\n"
"    sub \\p, \\acc\n"
"    exts.w \\acc, \\acc\n"
"    cmp/pz \\acc\n"
"    bt 32f\n"
"    neg \\acc, \\acc\n"
"32:\n"
"    .else\n"
"    mov \\q, r0\n"
"    sub \\p, r0\n"
"    exts.w r0, r0\n"
"    JO3DMIPABSMAX \\acc\n"
"    .endif\n"
"    swap.w \\q, r0\n"
"    swap.w \\p, r3\n"
"    sub r3, r0\n"
"    exts.w r0, r0\n"
"    JO3DMIPABSMAX \\acc\n"
"    .endm\n"
     /* JO3DMIDDLE: acc += 2 x the longest of |dx| and |dy| of (q - p) + (r - s), the screen positions packed (r0, r3 and the
        words 4 and 8 of the stack used) */
"    .macro JO3DMIDDLE p, q, r, s, acc\n"
"    mov \\q, r0\n"
"    sub \\p, r0\n"
"    exts.w r0, r0\n"
"    mov \\r, r3\n"
"    sub \\s, r3\n"
"    exts.w r3, r3\n"
"    add r3, r0\n"
"    cmp/pz r0\n"
"    bt 35f\n"
"    neg r0, r0\n"
"35: mov.l r0, @(4, r15)\n"
"    swap.w \\r, r0\n"
"    swap.w \\s, r3\n"
"    sub r3, r0\n"
"    exts.w r0, r0\n"
"    mov.l r0, @(8, r15)\n"
"    swap.w \\q, r0\n"
"    swap.w \\p, r3\n"
"    sub r3, r0\n"
"    exts.w r0, r0\n"
"    mov.l @(8, r15), r3\n"
"    add r3, r0\n"
"    cmp/pz r0\n"
"    bt 36f\n"
"    neg r0, r0\n"
"36: mov.l @(4, r15), r3\n"
"    cmp/gt r3, r0\n"
"    bf 37f\n"
"    mov r0, r3\n"
"37: add r3, r3\n"
"    add r3, \\acc\n"
"    .endm\n"
     /* Packed xy is big-endian. MOV.W sign-extends either coordinate directly. */
"    .macro JO3DRANGE v, x\n"
"    .if \\x\n"
"    mov.w @\\v, r0\n"
"    .else\n"
"    mov.w @(2, \\v), r0\n"
"    .endif\n"
"    cmp/gt r0, r2\n"
"    bf 38f\n"
"    mov r0, r2\n"
"38: cmp/gt r3, r0\n"
"    bf 39f\n"
"    mov r0, r3\n"
"39:\n"
"    .endm\n"
"    .pushsection .text.jo_hot.05,\"ax\",@progbits\n"
"    .align 2\n"
"    .global ___jo_3d_polygon_loop\n"
"___jo_3d_polygon_loop:\n"
"    mov.l r8, @-r15\n"
"    mov.l r9, @-r15\n"
"    mov.l r10, @-r15\n"
"    mov.l r11, @-r15\n"
"    mov.l r12, @-r15\n"
"    mov.l r13, @-r15\n"
"    mov.l r14, @-r15\n"
"    sts.l pr, @-r15\n"
"    add #-24, r15\n"                    /* 0: zmin, 4 and 8: JO3DMIDDLE, 12: draw mode bits (pre-clipping, end code), 16: the
                                            bytes from the indexes of a polygon to the next ones, 20: jo_3d_polygon_loop.mirror */
"    mov r4, r14\n"
"    mov r5, r8\n"
"    mov r6, r9\n"
"    mov.l @(0, r14), r10\n"
"    mov #72, r0\n"                      /* index_stride (beyond the displacements of mov.l) */
"    mov.l @(r0, r14), r0\n"
"    mov.l r0, @(16, r15)\n"
"    mov #104, r0\n"                     /* mirror */
"    mov.l @(r0, r14), r0\n"
"    mov.l r0, @(20, r15)\n"
"    bra 11f\n"
"    nop\n"
     /* (the slow path from the checks of the indexes: beyond the reach of a conditional branch, 256 bytes) */
"54: bra 8f\n"
"    nop\n"
     /* --- a polygon: r8 its vertex indexes (in the polygon, or apart: see jo_3d_set_polygon_indexes()), r9 attribute. The
        4 vertices (r4 to r7): indexes checked, 8 bytes each. The indexes are read 2 by 2 (aligned on 4 bytes, the first index
        in the high half) */
"5:  mov.l @(4, r8), r6\n"
"    mov.l @(8, r14), r0\n"
"    extu.w r4, r5\n"
"    shlr16 r4\n"
"    extu.w r6, r7\n"
"    shlr16 r6\n"
"    cmp/hs r0, r4\n"
"    bt 54b\n"
"    cmp/hs r0, r5\n"
"    bt 54b\n"
"    cmp/hs r0, r6\n"
"    bt 54b\n"
"    cmp/hs r0, r7\n"
"    bt 54b\n"
"    shll2 r4\n"
"    add r4, r4\n"
"    add r10, r4\n"
"    shll2 r5\n"
"    add r5, r5\n"
"    add r10, r5\n"
"    shll2 r6\n"
"    add r6, r6\n"
"    add r10, r6\n"
"    shll2 r7\n"
"    add r7, r7\n"
"    add r10, r7\n"
     /* depths and outcodes: all outside of the screen or behind the near plane, all too far */
"    mov.l @(4, r4), r1\n"
"    mov.l @(4, r5), r2\n"
"    mov.l @(4, r6), r3\n"
"    mov.l @(4, r7), r13\n"
"    mov r1, r0\n"
"    and r2, r0\n"
"    and r3, r0\n"
"    and r13, r0\n"
"    tst #47, r0\n"
"    bf 9f\n"
"    mov r1, r0\n"
"    cmp/gt r0, r2\n"
"    bt 1f\n"
"    mov r2, r0\n"
"1:  cmp/gt r0, r3\n"
"    bt 1f\n"
"    mov r3, r0\n"
"1:  cmp/gt r0, r13\n"
"    bt 1f\n"
"    mov r13, r0\n"
"1:  mov.l @(4, r14), r11\n"
"    cmp/gt r11, r0\n"
"    bt 9f\n"
"    mov.l r0, @r15\n"
     /* crossing the near plane or very far outside: the slow path */
"    mov r1, r0\n"
"    or r2, r0\n"
"    or r3, r0\n"
"    or r13, r0\n"
"    tst #48, r0\n"
"    bf 8f\n"
"    mov.l r0, @(12, r15)\n"             /* (the outcodes of the 4 vertices: the pre-clipping, see the label 2 below) */
     /* --- facing: cross product of the diagonals of the screen positions. Inside of the guard band (no JO_3D_CODE_GUARD),
        the differences of the coordinates fit in 16 bits: products of the low halves (muls.w), the coordinates are
        subtracted in the words without sign extension (the low half of a difference only depends on the low halves) */
"    mov.l @r4, r1\n"
"    mov.l @r5, r2\n"
"    mov.l @r6, r3\n"
"    mov.l @r7, r13\n"
"    swap.w r3, r12\n"
"    swap.w r1, r0\n"
"    sub r0, r12\n"                     /* keep x2 - x0 for the sliver test */
"    mov r13, r11\n"
"    sub r2, r11\n"
"    muls.w r12, r11\n"
"    swap.w r13, r11\n"
"    swap.w r2, r0\n"
"    sub r0, r11\n"
"    mov r3, r13\n"                     /* reload vertex 3 only for a possible sliver */
"    sub r1, r13\n"
"    sts macl, r0\n"
"    muls.w r11, r13\n"
"    mov.l @(20, r15), r13\n"           /* reflection mask */
"    sts macl, r11\n"
"    sub r11, r0\n"
"    xor r13, r0\n"
"    sub r13, r0\n"
"    cmp/pz r0\n"
"    bf 13f\n"
     /* --- front face (r0: the area x 2). A polygon seen as a thin line (see jo_3d_emit_sliver(), the test of
        jo_3d_is_sliver(): the extent is the longest diagonal, in chebyshev length): slow path. Most polygons leave at the
        first tests (10 cycles): the first diagonal less than JO_3D_SLIVER_EXTENT wide (both diagonals of a thin line are
        about as long as it; a thin line up and down the screen is not found: rare), then the area over
        2 x JO_3D_SLIVER_WIDTH x 512 (an extent of 512 at most inside the guard band) */
"    exts.w r12, r12\n"
"    add #64, r12\n"
"    mov #64, r11\n"
"    add r11, r11\n"
"    cmp/hi r11, r12\n"                 /* |x2 - x0| > 64 */
"    bf 3f\n"
"    mov #16, r11\n"
"    shll8 r11\n"                       /* 4096 */
"    cmp/ge r11, r0\n"
"    bt 3f\n"
"    mov r3, r11\n"
"    sub r1, r11\n"                     /* y2 - y0 */
"    muls.w r11, r11\n"
"    add #-64, r12\n"                  /* restore x2 - x0 */
"    mov.l @r7, r13\n"
"    sts macl, r11\n"
"    muls.w r12, r12\n"
"    sts macl, r12\n"
"    cmp/gt r11, r12\n"
"    bf 1f\n"
"    mov r12, r11\n"
"1:  mov #16, r12\n"
"    shll8 r12\n"                       /* 4096: JO_3D_SLIVER_EXTENT squared */
"    cmp/ge r12, r11\n"
"    bf 3f\n"
"    mov r13, r12\n"
"    sub r2, r12\n"                     /* y3 - y1 */
"    muls.w r12, r12\n"
"    sts macl, r12\n"
"    cmp/gt r11, r12\n"
"    bf 1f\n"
"    mov r12, r11\n"
"1:  swap.w r13, r12\n"
"    swap.w r2, r3\n"
"    sub r3, r12\n"                     /* x3 - x1 */
"    muls.w r12, r12\n"
"    sts macl, r12\n"
"    cmp/gt r11, r12\n"
"    bf 1f\n"
"    mov r12, r11\n"
     /* r11: the extent squared. A thin line: (area x 2)² < (2 x JO_3D_SLIVER_WIDTH)² x extent² = 64 x extent² */
"1:  muls.w r0, r0\n"
"    mov r11, r12\n"
"    shll2 r12\n"
"    shll2 r12\n"
"    shll2 r12\n"
"    sts macl, r0\n"
"    cmp/gt r0, r12\n"
"    bt 8f\n"
"    bra 3f\n"
"    nop\n"
"13: mov r0, r12\n"                     /* (the cross product of the diagonals: the area of the quad x 2) */
"    mov.b @r9, r0\n"                   /* back face: a single plane polygon is skipped, a dual plane one is mirrored */
"    tst r0, r0\n"
"    bf 12f\n"
     /* (a single plane quad is skipped when its 2 triangles face away: a quad of the ground is not flat, seen at a grazing
        angle one of its triangles can face the camera, the quad was skipped and the sea was seen through the ground.
        The area of the quad is the sum of the areas of the triangles 0 1 2 and 0 2 3) */
"    swap.w r2, r11\n"
"    swap.w r1, r0\n"
"    sub r0, r11\n"                     /* x1 - x0 */
"    mov r3, r13\n"
"    sub r1, r13\n"                     /* y2 - y0 */
"    muls.w r11, r13\n"
"    mov r2, r11\n"
"    sub r1, r11\n"                     /* y1 - y0 */
"    swap.w r3, r13\n"
"    sub r0, r13\n"                     /* x2 - x0 */
"    sts macl, r0\n"
"    muls.w r11, r13\n"
"    sts macl, r11\n"
"    sub r11, r0\n"                     /* area of the triangle 0 1 2 x 2 */
"    mov.l @(20, r15), r11\n"
"    xor r11, r0\n"
"    sub r11, r0\n"
"    cmp/pz r0\n"
"    bt 3f\n"
"    cmp/ge r0, r12\n"                  /* the triangle 0 2 3 faces the camera: area of the quad >= area of 0 1 2 */
"    bt 3f\n"
     /* --- next polygon (the branches of the loop meet here: in reach of the short branches) */
"9:  mov.l @(16, r15), r0\n"
"    add r0, r8\n"
"    add #12, r9\n"
"11: mov.l @(44, r14), r0\n"
"    cmp/hs r0, r8\n"
     /* (the next polygon: the start of the loop is beyond the reach of a conditional branch; r0 is read again there) */
"    bt/s 10f\n"
"    mov #1, r0\n"
"    bra 5b\n"
"    mov.l @r8, r4\n"                  /* first index pair, only after the end check */
     /* --- back face of a dual plane polygon: drawn mirrored, the vertices 0 and 1, 2 and 3 swapped (as jo_3d_emit_polygon()
        does: the same command). Half transparent: slow path (a big one mostly out of the screen is drawn in parts, see
        jo_3d_subdivision_level()). The dual plane back faces were the first cause of the slow path */
"12: mov.w @(4, r9), r0\n"
"    and #3, r0\n"
"    cmp/eq #3, r0\n"
"    bt 8f\n"
"    mov r4, r0\n"
"    mov r5, r4\n"
"    mov r0, r5\n"
"    mov r6, r0\n"
"    mov r7, r6\n"
"    bra 3f\n"
"    mov r0, r7\n"
     /* --- slow path (the polygon is not done yet: r8, r9 are still on it): __jo_3d_loop_polygon_slow(k, attribute) */
"53:\n"
"8:  mov r14, r4\n"
"    mov r9, r5\n"
"    mov.l 26f, r0\n"
"    jsr @r0\n"
"    nop\n"
"    tst r0, r0\n"
"    bf 9b\n"
"    mov #0, r0\n"
"10: add #24, r15\n"
"    lds.l @r15+, pr\n"
"    mov.l @r15+, r14\n"
"    mov.l @r15+, r13\n"
"    mov.l @r15+, r12\n"
"    mov.l @r15+, r11\n"
"    mov.l @r15+, r10\n"
"    mov.l @r15+, r9\n"
"    rts\n"
"    mov.l @r15+, r8\n"
     /* over a corner of the screen or beyond it (JO_3D_CODES_OVER_CORNER): __jo_3d_loop_misses_screen() */
"87: tst #12, r0\n"
"    bt 88f\n"
"    mov.l r7, @-r15\n"
"    mov.l r6, @-r15\n"
"    mov.l r5, @-r15\n"
"    mov.l r4, @-r15\n"
"    mov.l 86f, r0\n"
"    mov r14, r5\n"
"    jsr @r0\n"
"    mov r15, r4\n"
"    mov.l @r15+, r4\n"
"    mov.l @r15+, r5\n"
"    mov.l @r15+, r6\n"
"    tst r0, r0\n"
"    bt/s 88f\n"
"    mov.l @r15+, r7\n"
"    bra 9b\n"
"    nop\n"
     /* --- the sort flags stay in r12 (read once). A lit polygon (JO_3D_USE_LIGHT) is lit after its command (label 42) */
"3:  mov.l @(12, r15), r0\n"
"    tst #3, r0\n"
"    bf 87b\n"
"88: mov.b @(1, r9), r0\n"
"    mov r0, r12\n"
     /* a textured polygon with tiles is drawn in parts when its depths are spread (see jo_3d_subdivision_level()): slow path */
"    tst #4, r0\n"
"    bt 2f\n"
     /* (a textured polygon lit in detail by the point lights (JO_3D_LIGHT_IN_DETAIL): the slow path, see
      * jo_3d_light_detail_level()) */
"    tst #64, r0\n"
"    bf 53b\n"
"    mov.w @(2, r9), r0\n"
"    extu.w r0, r1\n"
"    mov.l 27f, r3\n"                   /* the flags of the texture: tiles (JO_3D_TEXTURE_HAS_TILES) */
"    mov r1, r0\n"
"    mov.b @(r0, r3), r0\n"
     /* (a texture without tiles: its polygons spread in depth are tested like the others, the C code asks for its tiles
      * (see jo_3d_tiles_wanted()); not the textures that never get them (JO_3D_TEXTURE_NO_TILES)) */
"    tst #1, r0\n"
"    bf 67f\n"
"    tst #8, r0\n"
"    bf 2f\n"
     /* (a texture drawn as a grid, JO_3D_TEXTURE_GRID: always the slow path, see jo_3d_emit_grid()) */
"67: tst #4, r0\n"
"    bf 53b\n"
     /* (spread in depth, max - min > min / 8: only then its tiles are looked at. Most polygons are not: they went through
      * the pointer to the tiles of their texture and its depth before this test, 12 instructions for nothing)
      * (maximum depth (r1), only when it is needed: here and for JO_3D_SORT_MAX) */
"    mov r1, r11\n"                     /* (the sprite kept) */
"    mov.l @(4, r4), r1\n"
"    mov.l @(4, r5), r0\n"
"    mov.l @(4, r6), r2\n"
"    mov.l @(4, r7), r3\n"
"    cmp/gt r1, r0\n"
"    bf 1f\n"
"    mov r0, r1\n"
"1:  cmp/gt r1, r2\n"
"    bf 1f\n"
"    mov r2, r1\n"
"1:  cmp/gt r1, r3\n"
"    bf 1f\n"
"    mov r3, r1\n"
"1:  mov.l r1, @(4, r15)\n"             /* maximum with outcodes, scratch until the sort key */
"    mov.l @r15, r0\n"
"    sub r0, r1\n"
"    shlr2 r0\n"                        /* (the depths are positive: no JO_3D_CODE_NEAR) */
"    shlr r0\n"
"    cmp/gt r1, r0\n"
"    bt 2f\n"
"    mov r11, r0\n"                     /* (sprite x 4: the pointer to its tiles, see __jo_3d_tiles) */
"    shll2 r0\n"
"    mov.l 20f, r1\n"
"    mov.l @(r0, r1), r1\n"             /* r1: the tiles of the texture (jo_3d_texture_tiles), none: __jo_3d_no_tiles */
"    tst r1, r1\n"
"    bf 67f\n"
"    mov.l 24f, r1\n"
"67:\n"
     /* (the polygons farther than the depth of the tiles are not drawn in parts, see jo_3d_set_texture_subdivision_depth():
      * fast path (the label 2: the sort key). 0: all the polygons. They went to the slow path (the label 8) before:
      * about 260 polygons per frame of a big scene emitted by the C code, about 3 ms on each CPU) */
"    mov.l @(8, r1), r0\n"
"    tst r0, r0\n"
"    bt 1f\n"
"    mov.l @r15, r1\n"                  /* minimum depth */
"    cmp/gt r0, r1\n"
"    bt 2f\n"
"1:  bra 50f\n"                         /* (spread: drawn in parts or not, see the label 50) */
"    nop\n"
"69: bra 8b\n"                         /* (the slow path, for the conditional branches below: out of their reach) */
"    nop\n"
     /* --- sort key: the depths (JO_3D_SORT_PREVIOUS: the key of the polygon before, kept by both loops) */
"52:\n"
"2:  mov r12, r0\n"
"    and #3, r0\n"
"    cmp/eq #3, r0\n"
"    bt 1f\n"                          /* the default sort: center */
"    tst r0, r0\n"
"    bf 70f\n"
"    bra 71f\n"                       /* (sorted with the previous polygon: out of line) */
"    mov.l @(40, r14), r1\n"
"    nop\n"                          /* (the instructions after it kept on 4 bytes: the fetches of the CPU) */
"70: cmp/eq #1, r0\n"
"    bf 2f\n"
"    bra 4f\n"
"    mov.l @r15, r1\n"                  /* minimum */
"2:  mov.l @(4, r4), r1\n"              /* maximum */
"    mov.l @(4, r5), r0\n"
"    cmp/gt r1, r0\n"
"    bf 2f\n"
"    mov r0, r1\n"
"2:  mov.l @(4, r6), r0\n"
"    cmp/gt r1, r0\n"
"    bf 2f\n"
"    mov r0, r1\n"
"2:  mov.l @(4, r7), r0\n"
"    cmp/gt r1, r0\n"
"    bf 4f\n"
"    bra 4f\n"
"    mov r0, r1\n"
"1:  mov.l @(4, r4), r1\n"              /* average: truncate each packed depth separately */
"    mov.l @(4, r5), r0\n"
"    mov.l @(4, r6), r2\n"
"    mov.l @(4, r7), r3\n"
"    shlr2 r1\n"
"    shlr2 r0\n"
"    shlr2 r2\n"
"    shlr2 r3\n"
"    add r0, r1\n"
"    add r2, r1\n"
"    add r3, r1\n"
"74:\n"
"4:  mov #-128, r0\n"
"    and r0, r1\n"
"    mov.l @(40, r14), r0\n"
"    mov.l r1, @r0\n"
     /* an untextured polygon that is not a polygon (lines): slow path */
"    mov r12, r0\n"
"    tst #4, r0\n"
"    bf 1f\n"
"    mov.w @(10, r9), r0\n"
"    and #15, r0\n"
"    cmp/eq #4, r0\n"
"    bt 1f\n"
"    bra 8b\n"
"    nop\n"
"1:  swap.w r1, r0\n"
"    exts.w r0, r0\n"
"    mov.l @(28, r14), r1\n"
"    add r1, r0\n"
"    cmp/pz r0\n"
"    bt 1f\n"
"    mov #0, r0\n"
"1:  mov.l 21f, r1\n"
"    cmp/gt r1, r0\n"
"    bf 1f\n"
"    mov r1, r0\n"
     /* --- the command: the table is full (slow path, it reports the error) */
"1:  mov.l @(20, r14), r2\n"
"    mov.l @r2, r3\n"
"    mov.l @(24, r14), r11\n"
"    cmp/hs r11, r3\n"
"    bt 69b\n"
"    mov.l @(16, r14), r11\n"
"    mov r3, r13\n"
"    add r13, r13\n"
"    add r13, r11\n"
"    mov.w r0, @r11\n"                  /* keys[used] */
"    shll2 r13\n"
"    shll2 r13\n"
"    mov.l @(12, r14), r11\n"
"    add r11, r13\n"                    /* commands + used * 32 */
"    add #1, r3\n"
"    mov.l r3, @r2\n"
"    mov.l @(36, r14), r2\n"
"    mov.w @r2, r0\n"
"    add #1, r0\n"
"    mov.w r0, @r2\n"
"    mov.l @r4, r0\n"
"    mov.l r0, @(12, r13)\n"
"    mov.l @r5, r0\n"
"    mov.l r0, @(16, r13)\n"
"    mov.l @r6, r0\n"
"    mov.l r0, @(20, r13)\n"
"    mov.l @r7, r0\n"
"    mov.l r0, @(24, r13)\n"
"    mov.w @(4, r9), r0\n"              /* gouraud table with the gouraud shading (a tint: the offset to the tinted copy) */
"    tst #4, r0\n"
"    bt 1f\n"
"    mov.w @(8, r9), r0\n"
"    tst r0, r0\n"
"    bt 2f\n"
"    mov.l @(52, r14), r1\n"
"    add r1, r0\n"
"    bra 2f\n"
"    shll16 r0\n"
"1:  mov #0, r0\n"
"2:  mov.l r0, @(28, r13)\n"
     /* (the draw mode bits of the polygon in the word 12 of the stack: the pre-clipping disabled when its 4 vertices are
        inside of the screen (no JO_3D_CODE_SCREEN in their outcodes, see jo_3d_pre_clipping()), the end code flag added
        to them below) */
"    mov.l @(12, r15), r0\n"
"    mov.l @(60, r14), r1\n"
"    tst #15, r0\n"
"    movt r0\n"
"    neg r0, r0\n"
"    and r1, r0\n"
"    mov.l r0, @(12, r15)\n"
"    mov r12, r0\n"
"    tst #4, r0\n"
"    bf 33f\n"                        /* (7: out of reach of a conditional branch) */
"    bra 7f\n"
"    mov.w @(4, r9), r0\n"
     /* texture: distorted sprite with the flips, the end codes disabled by a horizontal flip, the smaller copy for the size */
"33: mov.l @(12, r15), r0\n"             /* (the high speed shrink of all the textures, see jo_3d_set_high_speed_shrink()) */
"    mov.l 29f, r2\n"
"    mov.l @r2, r2\n"
"    or r2, r0\n"
"    mov.l r0, @(12, r15)\n"
"    mov.w @(10, r9), r0\n"
"    extu.w r0, r12\n"
"    and #48, r0\n"
"    or #2, r0\n"
"    shll16 r0\n"
"    mov.l r0, @r13\n"
"    mov.w @(2, r9), r0\n"
"    extu.w r0, r1\n"
"    mov r12, r0\n"
"    tst #16, r0\n"
"    bt 1f\n"
"    mov.l 22f, r2\n"
"    mov r1, r0\n"
"    mov.b @(r0, r2), r0\n"
"    tst r0, r0\n"
"    bt 1f\n"
"    mov.l @(12, r15), r0\n"
"    or #128, r0\n"
"    mov.l r0, @(12, r15)\n"
"1:  mov.l 27f, r2\n"                   /* the flags of the texture: smaller copies (JO_3D_TEXTURE_HAS_MIPMAPS) */
"    mov r1, r0\n"
"    mov.b @(r0, r2), r0\n"
"    tst #2, r0\n"
"    bf 32f\n"
"    bra 2f\n"
"    nop\n"
     /* the size on the screen (as __jo_3d_mipmap_select()): r11 the longest of the edges AB and DC, r12 of AD and BC (the
        longest of |dx| and |dy|). The screen positions (x in the high half, y in the low half) are inside of the guard
        band: the differences fit in 16 bits. The vertices (r4 to r7) are not used after */
"32: mov.l @r4, r4\n"
"    mov.l @r5, r5\n"
"    mov.l @r6, r6\n"
"    mov.l @r7, r7\n"
"    JO3DMIPEDGE r4, r5, r11, 1\n"
"    JO3DMIPEDGE r7, r6, r11\n"
"    JO3DMIPEDGE r4, r7, r12, 1\n"
"    JO3DMIPEDGE r5, r6, r12\n"
     /* __jo_3d_mipmaps[sprite]: a pointer per texture to its copies (levels 0, first 2, width 4, height 8, area 12) */
"    mov r1, r0\n"
"    shll2 r0\n"
"    mov.l 23f, r2\n"
"    mov.l @(r0, r2), r2\n"
"    mul.l r11, r12\n"
"    sts macl, r3\n"                   /* the area */
"    mov.l @(12, r2), r0\n"            /* bigger than the half size: the texture */
"    cmp/gt r0, r3\n"
"    bt 2f\n"
"    mov.w @(4, r2), r0\n"
"    extu.w r0, r0\n"
"    cmp/gt r0, r11\n"
"    bt 2f\n"
"    mov.w @(8, r2), r0\n"
"    extu.w r0, r0\n"
"    cmp/gt r0, r12\n"
"    bt 2f\n"
"    mov.w @(2, r2), r0\n"             /* the half size */
"    extu.w r0, r1\n"
"    mov.b @r2, r0\n"
"    cmp/eq #1, r0\n"
"    bt 2f\n"
"    mov.l @(16, r2), r0\n"
"    cmp/gt r0, r3\n"
"    bt 2f\n"
"    mov.w @(6, r2), r0\n"
"    extu.w r0, r0\n"
"    cmp/gt r0, r11\n"
"    bt 2f\n"
"    mov.w @(10, r2), r0\n"
"    extu.w r0, r0\n"
"    cmp/gt r0, r12\n"
"    bt 2f\n"
"    add #1, r1\n"                     /* the quarter size */
"2:  mov.l 25f, r2\n"                   /* texture address and size */
"    shll2 r1\n"
"    shll r1\n"
"    add r1, r2\n"
"    mov.l @(4, r2), r2\n"
"    bra 1f\n"
"    mov.l r2, @(8, r13)\n"
     /* polygon: no texture. Without a gouraud table (the table of the polygon: the colors in the order of its vertices), its
        vertices are rotated by one when the VDP1 draws it with fewer lines, as jo_3d_polygon_rotation_is_faster(): the lines
        max(DA, BC) + 1 (r12) and max(AB, CD) + 1 of the rotated polygon (r11), the costs x 6 (78 + AB + CD + 2 x |B + C - A - D|)
        x r12 (r3) and (78 + BC + DA + 2 x |C + D - A - B|) x r11 (r0) */
"7:  tst #4, r0\n"
"    bf 34f\n"
"    bra 40f\n"                       /* (out of line: the literals above stay in reach) */
"    nop\n"
"34: mov #4, r0\n"
"    shll16 r0\n"
"    mov.l r0, @r13\n"
"    mov #0, r0\n"
"    mov.l r0, @(8, r13)\n"
     /* draw mode with the clipping of the window and the end code flag, color */
"1:\n"
#ifdef JO_3D_FINISH_COMMANDS
     /* (the attribute of the polygon in the link of the command, not used by the VDP1: see jo_3d_finish_commands()) */
"    mov r9, r0\n"
"    add #1, r0\n"
"    mov.w r0, @(2, r13)\n"
#endif
"    mov.w @(4, r9), r0\n"
"    extu.w r0, r11\n"
"    mov.l @(32, r14), r0\n"
"    or r0, r11\n"
"    mov.l @(12, r15), r0\n"
"    or r0, r11\n"
"    shll16 r11\n"
"    mov.w @(6, r9), r0\n"
"    extu.w r0, r0\n"
"    or r0, r11\n"
"    mov.b @(1, r9), r0\n"
"    tst #8, r0\n"
"    bf 42f\n"
"    bra 9b\n"
"    mov.l r11, @(4, r13)\n"
     /* lit polygon: out of line (the literals above stay in reach), its draw mode and its color (r11) not written yet */
"42: bra 75f\n"
"    nop\n"
"    .align 2\n"
"20: .long ___jo_3d_tiles\n"
"24: .long ___jo_3d_no_tiles\n"
"21: .long 0xFFFF\n"
"22: .long ___jo_sprite_end_codes\n"
"23: .long ___jo_3d_mipmaps\n"
"27: .long ___jo_3d_texture_flags\n"
"25: .long ___jo_sprite_def\n"
"26: .long ___jo_3d_loop_polygon_slow\n"
"86: .long ___jo_3d_loop_misses_screen\n"
"29: .long ___jo_3d_high_speed_shrink\n"
     /* lit polygon (JO_3D_USE_LIGHT), the usual case first: a texture with a gouraud table (RGB or 16 colors lookup table, not
        a shadow), an object whose light is simple (jo_3d_polygon_loop.lit: its light ready, its scale uniform, not in high
        resolution), a unit normal. The same level as below (16 + (min(|d|, 1) x 16 - 1) >> 16, a texture is lit on both
        sides) and the draw mode written once with the gouraud. Any other case: the draw mode written, then the general way
        (66). r0: the options of the attribute, r11: the draw mode and the color of the command.
        The normal is measured once: JO_3D_UNIT_NORMAL is set in the options of the attribute, until
        jo_3d_mesh_normals_changed(). It is 12 bytes before the vertex indexes of the polygon (r8), or found from the
        attribute when the indexes are apart */
"75: and #36, r0\n"
"    cmp/eq #4, r0\n"
"    bf 76f\n"
"    swap.w r11, r0\n"
"    mov r0, r1\n"
"    and #56, r0\n"
"    cmp/eq #40, r0\n"
"    bt 1f\n"
"    cmp/eq #8, r0\n"
"    bf 76f\n"
"1:  mov r1, r0\n"
"    and #7, r0\n"
"    cmp/eq #1, r0\n"
"    bt 76f\n"
"78: mov #108, r0\n"
"    mov.l @(r0, r14), r3\n"
"    cmp/pl r3\n"
"    bf 77f\n"
"    mov.l @(16, r15), r0\n"
"    cmp/eq #20, r0\n"
"    bf 79f\n"
"    mov r8, r2\n"
"    add #-12, r2\n"
"80: mov.b @(1, r9), r0\n"
"    tst #128, r0\n"
"    bt 82f\n"
"83: mov #84, r0\n"
"    mov.l @(r0, r14), r7\n"
"    mov r7, r4\n"
"    add #4, r4\n"
"    clrmac\n"
"    mac.l @r2+, @r4+\n"
"    mac.l @r2+, @r4+\n"
"    mac.l @r2+, @r4+\n"
"    sts mach, r5\n"
"    sts macl, r6\n"
"    xtrct r5, r6\n"
"    mov r3, r0\n"                      /* (JO_3D_LIT_UNIT_SCALE: the product by the inverse of the scale changes nothing) */
"    cmp/eq #2, r0\n"
"    bt 1f\n"
"    mov.l @(16, r7), r1\n"
"    dmuls.l r1, r6\n"
"    sts mach, r5\n"
"    sts macl, r6\n"
"    xtrct r5, r6\n"
"1:  cmp/pz r6\n"
"    bt 1f\n"
"    neg r6, r6\n"
"1:  mov #1, r1\n"
"    shll16 r1\n"
"    cmp/gt r1, r6\n"
"    bf 1f\n"
"    mov r1, r6\n"
"1:  tst r6, r6\n"
"    bt 1f\n"
"    add #-1, r6\n"
"1:  shlr8 r6\n"
"    shlr2 r6\n"
"    shlr2 r6\n"
#ifdef JO_COMPILE_WITH_3D_CEL_SHADING_SUPPORT
"    mov #112, r0\n"
"    mov.l @(r0, r14), r1\n"
"    mov r6, r0\n"
"    add #16, r0\n"
"    mov.b @(r0, r1), r6\n"
"    add #-16, r6\n"
#endif
     /* (the gouraud in the draw mode: the half transparency or the half luminance kept) */
"    swap.w r11, r0\n"
"    or #4, r0\n"
"    tst #2, r0\n"
"    bf 1f\n"
"    mov #-2, r1\n"
"    and r1, r0\n"
"1:  swap.w r0, r11\n"
"    mov.l r11, @(4, r13)\n"
"    mov r6, r0\n"
"    add #-16, r0\n"
"    bra 9b\n"
"    mov.w r0, @(28, r13)\n"
     /* (the light of the object not asked yet: __jo_3d_loop_lit(); not simple: the general way) */
"77: tst r3, r3\n"
"    bf 76f\n"
"    mov.l 84f, r0\n"
"    jsr @r0\n"
"    mov r14, r4\n"
"    bra 78b\n"
"    nop\n"
     /* (the vertex indexes apart: the polygon of the attribute, polygons + (a - attributes) x 5 / 3) */
"79: mov #80, r0\n"
"    mov.l @(r0, r14), r1\n"
"    mov r9, r2\n"
"    sub r1, r2\n"
"    mov.l 46f, r1\n"
"    mul.l r1, r2\n"
"    sts macl, r2\n"
"    mov #76, r0\n"
"    mov.l @(r0, r14), r1\n"
"    bra 80b\n"
"    add r1, r2\n"
     /* (a normal not measured yet: a unit vector (jo_3d_is_unit_normal()) when |n|^2 + 2^24 - 2^32 is in [0, 0x0201FFFF]) */
"82: mov r2, r1\n"
"    mov r2, r4\n"
"    clrmac\n"
"    mac.l @r1+, @r4+\n"
"    mac.l @r1+, @r4+\n"
"    mac.l @r1+, @r4+\n"
"    sts mach, r5\n"
"    sts macl, r6\n"
"    mov.l 47f, r0\n"
"    clrt\n"
"    addc r0, r6\n"
"    mov #0, r0\n"
"    addc r0, r5\n"
"    mov r5, r0\n"
"    cmp/eq #1, r0\n"
"    bf 76f\n"
"    mov.l 48f, r0\n"
"    cmp/hi r0, r6\n"
"    bt 76f\n"
"    mov.b @(1, r9), r0\n"
"    or #128, r0\n"
"    bra 83b\n"
"    mov.b r0, @(1, r9)\n"
"76: mov.l r11, @(4, r13)\n"
     /* lit polygon (JO_3D_USE_LIGHT): lit here as jo_3d_apply_light() when the light context of the object is ready, its scale
        uniform and the normal a unit vector (the usual case), else by __jo_3d_light_command(k, command, attribute). r11:
        sort, r12: the color mode, r7: the light context, r2: the polygon, r3: the level of the light (0 to 31) */
"66: mov.b @(1, r9), r0\n"             /* not lit (as jo_3d_is_lit()): JO_3D_USE_PALETTE, or a color mode other than RGB, 16
                                            colors lookup table, 16 colors bank with the palette lighting */
"    extu.b r0, r11\n"
"    tst #32, r0\n"
"    bf 43f\n"
"    mov.w @(4, r9), r0\n"
"    and #56, r0\n"
"    mov r0, r12\n"
"    cmp/eq #40, r0\n"
"    bt 44f\n"
"    cmp/eq #8, r0\n"
"    bt 44f\n"
"    tst r0, r0\n"
"    bf 43f\n"
"    mov #88, r0\n"
"    mov.l @(r0, r14), r0\n"
"    tst r0, r0\n"
"    bt 43f\n"
"44: mov #84, r0\n"                     /* the light context: ready, uniform scale */
"    mov.l @(r0, r14), r7\n"
"    mov.b @r7, r0\n"
"    tst r0, r0\n"
"    bt 67f\n"
"    mov.b @(1, r7), r0\n"
"    tst r0, r0\n"
"    bt 45f\n"
     /* the polygon of the attribute: polygons + (a - attributes) x 5 / 3 (a multiple of 12: an exact division by 3, a
        product by its inverse modulo 2^32) */
"    mov #80, r0\n"
"    mov.l @(r0, r14), r1\n"
"    mov r9, r2\n"
"    sub r1, r2\n"
"    mov.l 46f, r1\n"
"    mul.l r1, r2\n"
"    sts macl, r2\n"
"    mov #76, r0\n"
"    mov.l @(r0, r14), r1\n"
"    add r1, r2\n"
     /* a unit normal (jo_3d_is_unit_normal()): |n|^2 + 2^24 - 2^32 in [0, 0x0201FFFF] */
"    mov r2, r3\n"
"    mov r2, r4\n"
"    clrmac\n"
"    mac.l @r3+, @r4+\n"
"    mac.l @r3+, @r4+\n"
"    mac.l @r3+, @r4+\n"
"    sts mach, r5\n"
"    sts macl, r6\n"
"    mov.l 47f, r0\n"
"    clrt\n"
"    addc r0, r6\n"
"    mov #0, r0\n"
"    addc r0, r5\n"
"    mov r5, r0\n"
"    cmp/eq #1, r0\n"
"    bf 45f\n"
"    mov.l 48f, r0\n"
"    cmp/hi r0, r6\n"
"    bf 62f\n"
"45: mov r14, r4\n"                     /* the C function */
"    mov r13, r5\n"
"    mov r9, r6\n"
"    mov.l 49f, r0\n"
"    jsr @r0\n"
"    nop\n"
"43: bra 9b\n"
"    nop\n"
     /* the first lit polygon of the object: its light prepared (__jo_3d_loop_prepare_light()), then lit here */
"67: mov.l 68f, r0\n"
"    jsr @r0\n"
"    mov r7, r4\n"
"    bra 44b\n"
"    nop\n"
     /* d = (n . l) x the inverse of the scale (jo_fixed_dot(), jo_fixed_mult()), within [-1, 1]; a texture is lit on both
        sides (d <= 0) */
"62: mov r7, r4\n"
"    add #4, r4\n"
"    mov r2, r3\n"
"    clrmac\n"
"    mac.l @r3+, @r4+\n"
"    mac.l @r3+, @r4+\n"
"    mac.l @r3+, @r4+\n"
"    sts mach, r5\n"
"    sts macl, r6\n"
"    xtrct r5, r6\n"
"    mov.l @(16, r7), r1\n"
"    dmuls.l r1, r6\n"
"    sts mach, r5\n"
"    sts macl, r6\n"
"    xtrct r5, r6\n"
"    mov #1, r1\n"
"    shll16 r1\n"
"    cmp/gt r1, r6\n"
"    bf 1f\n"
"    mov r1, r6\n"
"1:  neg r1, r1\n"
"    cmp/ge r1, r6\n"
"    bt 1f\n"
"    mov r1, r6\n"
"1:  mov r11, r0\n"
"    tst #4, r0\n"
"    bt 1f\n"
"    cmp/pl r6\n"
"    bf 1f\n"
"    neg r6, r6\n"
     /* the level: 16 + (-16 d +/- 1) >> 16 */
"1:  mov #16, r3\n"
"    tst r6, r6\n"
"    bt 1f\n"
"    mov r6, r1\n"
"    shll2 r1\n"
"    shll2 r1\n"
"    neg r1, r1\n"
"    cmp/pl r6\n"
"    movt r0\n"
"    add r0, r0\n"
"    add #-1, r0\n"
"    add r0, r1\n"
"    shlr16 r1\n"
"    exts.w r1, r1\n"
"    add r1, r3\n"
     /* the palette lighting (jo_3d_set_palette_light()): a texture in a color bank, or a color of the palette: the color +
        ((level x levels) >> 5) x stride */
"1:\n"
#ifdef JO_COMPILE_WITH_3D_CEL_SHADING_SUPPORT
     /* cel shading: the level of its band (jo_3d_polygon_loop.light_bands, see jo_3d_set_light_bands()) */
"    mov #112, r0\n"
"    mov.l @(r0, r14), r1\n"
"    mov r3, r0\n"
"    mov.b @(r0, r1), r3\n"
#endif
"    mov #88, r0\n"
"    mov.l @(r0, r14), r1\n"
"    tst r1, r1\n"
"    bt 63f\n"
"    mov r11, r0\n"
"    tst #4, r0\n"
"    bt 1f\n"
"    tst r12, r12\n"
"    bf 63f\n"
"    bra 64f\n"
"    nop\n"
"1:  mov.w @(6, r9), r0\n"
"    cmp/pz r0\n"
"    bf 63f\n"
"64: mul.l r3, r1\n"
"    sts macl, r1\n"
"    shlr2 r1\n"
"    shlr2 r1\n"
"    shlr r1\n"
"    mov #92, r0\n"
"    mov.l @(r0, r14), r0\n"
"    mul.l r0, r1\n"
"    sts macl, r1\n"
"    mov.w @(6, r9), r0\n"
"    add r1, r0\n"
"    bra 9b\n"
"    mov.w r0, @(6, r13)\n"
     /* a texture: gouraud with the table of the level (not in high resolution; the shadow not lit; the half transparency
        or the half luminance kept) */
"63: mov r11, r0\n"
"    tst #4, r0\n"
"    bt 65f\n"
"    mov #100, r0\n"
"    mov.l @(r0, r14), r0\n"
"    tst r0, r0\n"
"    bf 43b\n"
"    mov.w @(4, r13), r0\n"
"    mov r0, r1\n"
"    and #7, r0\n"
"    cmp/eq #1, r0\n"
"    bt 43b\n"
"    and #3, r0\n"
"    tst #2, r0\n"
"    bf 1f\n"
"    mov #0, r0\n"
"1:  or #4, r0\n"
"    mov r0, r2\n"
"    mov #-8, r0\n"
"    and r0, r1\n"
"    or r2, r1\n"
"    mov r1, r0\n"
"    mov.w r0, @(4, r13)\n"
"    mov #-32, r0\n"
"    add r3, r0\n"
"    bra 9b\n"
"    mov.w r0, @(28, r13)\n"
     /* no texture, a RGB color: each component + level - 16, between 0 and 31 (jo_3d_light_clamp) */
"65: mov.w @(6, r9), r0\n"
"    cmp/pz r0\n"
"    bt 43b\n"
"    extu.w r0, r1\n"
"    mov #96, r0\n"
"    mov.l @(r0, r14), r2\n"
"    add r3, r2\n"
"    mov r1, r0\n"
"    shlr8 r0\n"
"    shlr2 r0\n"
"    and #31, r0\n"
"    mov.b @(r0, r2), r4\n"
"    mov r1, r0\n"
"    shlr2 r0\n"
"    shlr2 r0\n"
"    shlr r0\n"
"    and #31, r0\n"
"    mov.b @(r0, r2), r5\n"
"    mov r1, r0\n"
"    and #31, r0\n"
"    mov.b @(r0, r2), r6\n"
"    shll8 r4\n"
"    shll2 r4\n"
"    shll2 r5\n"
"    shll2 r5\n"
"    shll r5\n"
"    or r5, r4\n"
"    or r6, r4\n"
"    mov #-128, r0\n"
"    shll8 r0\n"
"    or r4, r0\n"
"    bra 9b\n"
"    mov.w r0, @(6, r13)\n"
"    .align 2\n"
"46: .long 0x55555557\n"                /* 5 x the inverse of 3 modulo 2^32 */
"47: .long 0x01000000\n"
"48: .long 0x0201FFFF\n"
"49: .long ___jo_3d_light_command\n"
"68: .long ___jo_3d_loop_prepare_light\n"
"84: .long ___jo_3d_loop_lit\n"
     /* --- an untextured polygon: its vertices rotated by one when the VDP1 draws it faster (see the label 7) */
"40: mov.l @r4, r4\n"
"    mov.l @r5, r5\n"
"    mov.l @r6, r6\n"
"    mov.l @r7, r7\n"
"    JO3DMIPEDGE r4, r5, r1, 1\n"        /* AB */
"    JO3DMIPEDGE r6, r7, r11, 1\n"       /* CD */
"    JO3DMIPEDGE r5, r6, r2, 1\n"        /* BC */
"    JO3DMIPEDGE r7, r4, r12, 1\n"       /* DA */
"    mov r1, r0\n"
"    cmp/gt r0, r11\n"
"    bf 1f\n"
"    mov r11, r0\n"
"1:  add r11, r1\n"                     /* AB + CD */
"    add #1, r0\n"
"    mov r0, r11\n"                     /* lines of the rotated polygon */
"    mov r12, r0\n"
"    cmp/gt r0, r2\n"
"    bf 1f\n"
"    mov r2, r0\n"
"1:  add r12, r2\n"                     /* BC + DA */
"    add #1, r0\n"
"    mov r0, r12\n"                     /* lines of the polygon */
"    JO3DMIDDLE r4, r5, r6, r7, r1\n"    /* + 2 x |(B - A) + (C - D)| */
"    JO3DMIDDLE r5, r6, r7, r4, r2\n"    /* + 2 x |(C - B) + (D - A)| */
"    add #78, r1\n"
"    mul.l r12, r1\n"
"    sts macl, r3\n"
"    add #78, r2\n"
"    mul.l r11, r2\n"
"    sts macl, r0\n"
"    cmp/hs r3, r0\n"
"    bt 41f\n"
"    mov.l r5, @(12, r13)\n"
"    mov.l r6, @(16, r13)\n"
"    mov.l r7, @(20, r13)\n"
"    mov.l r4, @(24, r13)\n"
"41: bra 34b\n"
"    nop\n"
     /* --- a textured polygon with tiles whose depths are spread: not drawn in parts in these cases, as
        jo_3d_subdivision_level() (else the slow path): no vertex out of the screen (JO_3D_CODE_SCREEN, JO_3D_CODE_VIEW), the
        window without clipping (jo_3d_draw_polygon_general() skips the polygons out of its rectangle), and
        the size on the screen under 4 x the distortion allowed, or a distortion
        surely under it: bound jo_3d_edge_level() by the longest screen extent and the full depth range.
        The edge test compares products directly, without rounding the error to whole pixels. */
"50: mov.l @(32, r14), r0\n"
"    tst r0, r0\n"
"    bt 56f\n"
     /* a clipped window (a room seen through a door): out of its rectangle, not drawn (see jo_3d_is_outside_window());
      * inside, tested like the polygons of the other windows (they all went to the slow path, which drew most of them as
      * one polygon) */
"    mov.w @r4, r2\n"
"    mov r2, r3\n"
"    JO3DRANGE r5, 1\n"
"    JO3DRANGE r6, 1\n"
"    JO3DRANGE r7, 1\n"                /* r2: xmin, r3: xmax */
"    mov r14, r1\n"
"    add #64, r1\n"
"    mov.w @r1+, r0\n"                 /* the left of the window */
"    cmp/gt r3, r0\n"
"    bt 60f\n"
"    mov.w @r1+, r0\n"                 /* its right */
"    cmp/gt r0, r2\n"
"    bt 60f\n"
"    mov.w @(2, r4), r0\n"
"    mov r0, r2\n"
"    mov r0, r3\n"
"    JO3DRANGE r5, 0\n"
"    JO3DRANGE r6, 0\n"
"    JO3DRANGE r7, 0\n"                /* r2: ymin, r3: ymax */
"    mov.w @r1+, r0\n"                 /* its top */
"    cmp/gt r3, r0\n"
"    bt 60f\n"
"    mov.w @r1+, r0\n"                 /* its bottom */
"    cmp/gt r0, r2\n"
"    bf 56f\n"
"60: bra 9b\n"                         /* (out of the window: the next polygon) */
"    nop\n"
"56:\n"
"    mov.l @(12, r15), r0\n"            /* outcodes already combined before the facing test */
"    tst #79, r0\n"
"    bt 57f\n"
     /* (a vertex out of the screen (in the guard band: projected): the slow path only for a half transparent polygon (see
      * jo_3d_subdivision_level_unbudgeted()); the others are tested here like the ones on the screen (they all went to
      * the slow path, the C code found most of them drawn as one polygon) */
"    mov.w @(4, r9), r0\n"               /* draw mode: JO_VDP1_COLOR_CALC_HALF_TRANSPARENT (3) */
"    and #3, r0\n"
"    cmp/eq #3, r0\n"
"    bf 57f\n"
"    bra 54f\n"
"    nop\n"
"57:\n"
     /* (the budget of the subdivisions of the frame spent: drawn as one, the fast path, see jo_3d_subdivision_level()) */
"    mov.l @(56, r14), r0\n"
"    cmp/eq #2, r0\n"                   /* (JO_3D_SUBDIVISION_NOT_KNOWN: asked once per object, the 4 vertices kept) */
"    bf 1f\n"
"    mov.l r4, @-r15\n"
"    mov.l r5, @-r15\n"
"    mov.l r6, @-r15\n"
"    mov.l r7, @-r15\n"
"    mov.l 81f, r0\n"
"    jsr @r0\n"
"    mov r14, r4\n"
"    mov.l @r15+, r7\n"
"    mov.l @r15+, r6\n"
"    mov.l @r15+, r5\n"
"    mov.l @r15+, r4\n"
"1:  tst r0, r0\n"
"    bt 60f\n"                           /* (55 is out of reach of a conditional branch) */
"    bra 55f\n"
"    nop\n"
"60:\n"
"    mov.w @(2, r9), r0\n"               /* the tiles of the texture (its pointer: sprite x 4) */
"    extu.w r0, r0\n"
"    shll2 r0\n"
"    mov.l 51f, r1\n"
"    mov.l @(r0, r1), r1\n"
"    tst r1, r1\n"
"    bf 68f\n"
"    mov.l 28f, r1\n"
"68:\n"
"    mov.b @(1, r1), r0\n"               /* the distortion allowed (0: see jo_3d_cut_limit()) */
"    extu.b r0, r0\n"
"    tst r0, r0\n"
"    bf 1f\n"
"    mov.l 89f, r0\n"                   /* (its half pixels: 2 x the distortion) */
"    bra 3f\n"
"    mov.b @r0, r0\n"
"1:  shll r0\n"
"3:  mov r0, r13\n"                      /* 2 x distortion along an edge */
"    shll r0\n"
"    mov r0, r11\n"                      /* 4 x distortion */
     /* the size on the screen: the longest of the ranges of x and y (r1) */
"    mov.w @r4, r2\n"
"    mov r2, r3\n"
"    JO3DRANGE r5, 1\n"
"    JO3DRANGE r6, 1\n"
"    JO3DRANGE r7, 1\n"
"    sub r2, r3\n"
"    mov r3, r1\n"
"    mov.w @(2, r4), r0\n"
"    mov r0, r2\n"
"    mov r0, r3\n"
"    JO3DRANGE r5, 0\n"
"    JO3DRANGE r6, 0\n"
"    JO3DRANGE r7, 0\n"
"    sub r2, r3\n"
"    cmp/gt r1, r3\n"
"    bf 1f\n"
"    mov r3, r1\n"
"1:  cmp/gt r1, r11\n"
"    bt 55f\n"
     /* the depths without their outcodes: zmin (r2), zmax (r3) */
"    mov #-128, r11\n"
"    mov.l @r15, r2\n"
"    mov.l @(4, r15), r3\n"              /* masking preserves the order of the packed depths */
"    and r11, r2\n"
"    and r11, r3\n"
"    mov r3, r0\n"
"    sub r2, r0\n"
"    dmulu.l r1, r0\n"                   /* size x (zmax - zmin): r11, r0 */
"    add r2, r3\n"
"    add #-2, r3\n"
"    sts mach, r11\n"
"    sts macl, r0\n"
"    dmulu.l r13, r3\n"                  /* 2 x distortion x (zmax + zmin - 2): r2, r3 */
"    sts mach, r2\n"
"    sts macl, r3\n"
"    cmp/hs r2, r11\n"
"    bf 55f\n"
"    cmp/eq r2, r11\n"
"    bf 59f\n"
"    cmp/hs r3, r0\n"
"    bf 55f\n"
"    bra 59f\n"
"    nop\n"
"54: bra 53b\n"
"    nop\n"
"55: bra 52b\n"
"    nop\n"
     /* (over the bound: __jo_3d_loop_parts(k, attribute) tests its edges. JO_3D_LOOP_PARTS_NONE: drawn as one here (most of
      * them, the slow path found that for each one), JO_3D_LOOP_PARTS_SLOW: the slow path, else drawn in parts: the next
      * polygon) */
"59: mov.l r4, @-r15\n"
"    mov.l r5, @-r15\n"
"    mov.l r6, @-r15\n"
"    mov.l r7, @-r15\n"
"    mov r9, r5\n"
"    mov.l 82f, r0\n"
"    jsr @r0\n"
"    mov r14, r4\n"
"    mov.l @r15+, r7\n"
"    mov.l @r15+, r6\n"
"    mov.l @r15+, r5\n"
"    mov.l @r15+, r4\n"
"    tst r0, r0\n"
"    bt 55b\n"
"    cmp/eq #1, r0\n"
"    bt 54b\n"
"    bra 9b\n"
"    nop\n"
     /* --- JO_3D_SORT_PREVIOUS (r1: the address of the key of the CPU, its previous_attribute 76 bytes after). The polygon just
        before was sorted here: the same key. Else __jo_3d_previous_key(k, attribute), the vertices (r4 to r7) kept */
"71: mov #76, r0\n"
"    mov.l @(r0, r1), r3\n"
"    mov r9, r2\n"
"    add #-12, r2\n"
"    cmp/eq r3, r2\n"
"    bf 72f\n"
"    mov.l r9, @(r0, r1)\n"
"    bra 74b\n"
"    mov.l @r1, r1\n"
"72: mov.l r4, @-r15\n"
"    mov.l r5, @-r15\n"
"    mov.l r6, @-r15\n"
"    mov.l r7, @-r15\n"
"    mov r14, r4\n"
"    mov.l 73f, r0\n"
"    jsr @r0\n"
"    mov r9, r5\n"
"    mov r0, r1\n"
"    mov.l @r15+, r7\n"
"    mov.l @r15+, r6\n"
"    mov.l @r15+, r5\n"
"    bra 74b\n"
"    mov.l @r15+, r4\n"
"    .align 2\n"
"73: .long ___jo_3d_previous_key\n"
"51: .long ___jo_3d_tiles\n"
"28: .long ___jo_3d_no_tiles\n"
"81: .long ___jo_3d_loop_subdivision_budget\n"
"82: .long ___jo_3d_loop_parts\n"
"89: .long ___jo_3d_cut_half_pixels + 0x20000000\n"
"    .popsection\n"
);
#endif

#ifdef JO_3D_FINISH_COMMANDS
/** @brief Most polygons of a range finished by jo_3d_finish_commands(): their attributes in 64 KB */
# define JO_3D_FINISH_MAX_POLYGONS          (65536 / sizeof(jo_3d_polygon_attribute))
/** @brief x / 3 = (x x this) >> 17, exact up to 2^16 */
# define JO_3D_INVERSE_3                    (43691u)

/** @brief The light at the vertices (see jo_3d_apply_smooth_light()) then the fog (see jo_3d_apply_fog()) of the commands of a
 *  range of polygons drawn by the assembly loop: it leaves in the link of its commands (not read by the VDP1) the low half
 *  of the address of the attribute of their polygon, + 1 (the commands of the slow path are finished, their link is 0)
 *  @param ctx CPU
 *  @param command First command
 *  @param end After the last command
 *  @param loop Parameters of the loop (its range)
 *  @param indexes Vertex indexes of the first polygon of the range
 *  @param fog The fog reaches the object
 */
static __attribute__((noinline)) void       jo_3d_finish_commands(jo_3d_cpu_context * const ctx, jo_vdp1_command *command,
                                                                  const jo_vdp1_command * const end, const jo_3d_polygon_loop * const loop,
                                                                  const unsigned char * const indexes, const bool fog)
{
    const jo_3d_vertex                      *order[4];
    const jo_3d_vertex                      *first;
    const jo_3d_vertex * const              vertices = ctx->vertices;
    const jo_3d_polygon_attribute           *a;
    const unsigned int                      *corners;
    unsigned int                            offset;

    for (; command < end; ++command)
    {
        if (command->link == 0)
            continue;
        offset = (unsigned short)(command->link - 1 - (unsigned int)loop->attributes);
        command->link = 0;
        // (the place of the attribute in the range: an exact division by its size, 12 bytes)
        offset = (JO_DIV_BY_4(offset) * JO_3D_INVERSE_3) >> 17;
        a = &loop->attributes[offset];
        corners = (const unsigned int *)(indexes + offset * loop->index_stride);
        order[0] = &vertices[corners[0] >> 16];
        order[1] = &vertices[corners[0] & JO_3D_INDEX_LOW_MASK];
        order[2] = &vertices[corners[1] >> 16];
        order[3] = &vertices[corners[1] & JO_3D_INDEX_LOW_MASK];
        // (the vertices in the order of the command: rotated by one, see jo_3d_polygon_rotation_is_faster())
        if (((const jo_3d_command_word *)command)[3] != (unsigned int)order[0]->xy)
        {
            first = order[0];
            order[0] = order[1];
            order[1] = order[2];
            order[2] = order[3];
            order[3] = first;
        }
#ifdef JO_COMPILE_WITH_3D_SMOOTH_LIGHT_SUPPORT
        // (the light of the object is ready: the loop lit the command)
        if (ctx->smooth != JO_NULL && jo_3d_is_lit(a))
            jo_3d_apply_smooth_light(ctx, command, order, a, loop->light);
#endif
#ifdef JO_COMPILE_WITH_3D_FOG_SUPPORT
        // (not the polygons before the start of the fog)
        if (fog && (order[0]->zc > ctx->fog->start || order[1]->zc > ctx->fog->start || order[2]->zc > ctx->fog->start ||
                    order[3]->zc > ctx->fog->start))
            jo_3d_apply_fog(ctx, (jo_3d_command_word *)command, order, a);
#else
        JO_UNUSED_ARG(fog);
#endif
    }
}
#endif

/** @brief An object that is not drawn: no key for the next one sorted with it (JO_3D_SORT_PREVIOUS), the key was the one of an
 *  object before. An object sorted with the one before it itself: the key is kept */
static __attribute__((noinline)) void       jo_3d_not_drawn(jo_3d_cpu_context * const ctx, const jo_3d_polygon_data * const pdata)
{
    if (pdata->polygon_count > 0 && (pdata->attributes[0].sort & JO_3D_SORT_MASK) != JO_3D_SORT_PREVIOUS)
        ctx->previous_polygon_z = JO_3D_NO_PREVIOUS_KEY;
}

/** @brief Polygons of a mesh from which its points are tested together: all of them out of the screen on the same side,
 *  no polygon is read */
# define JO_3D_MESH_REJECTION_POLYGONS      (16)

/** @brief The size of the area where a window draws (a clipped window of windows apart is a screen of its own: its
 *  rectangle, see jo_3d_window_clip()) */
/** @brief Right of the area of a window that is not on the screen (apart from the code run for each object) */
static __attribute__((noinline)) int        jo_3d_window_area_right(const int window)
{
    return (__jo_vdp1_window_area_right(window));
}

/** @brief Bottom of the area of a window that is not on the screen (apart from the code run for each object) */
static __attribute__((noinline)) int        jo_3d_window_area_bottom(const int window)
{
    return (__jo_vdp1_window_area_bottom(window));
}

static  __jo_force_inline void              jo_3d_window_size(const jo_vdp1_window * const w, const int window, int * const right, int * const bottom)
{
    *right = w->screen ? w->right - w->left : jo_3d_window_area_right(window);
    *bottom = w->screen ? w->bottom - w->top : jo_3d_window_area_bottom(window);
}

/** @brief The parameters of the polygon loop that come from the window and from the settings of a CPU (the same for all
 *  the objects drawn with them) */
static  __jo_force_inline void              jo_3d_set_loop_view(jo_3d_cpu_context * const ctx, jo_vdp1_window * const w, const jo_fixed near_z,
                                                                const int right, const int bottom, jo_3d_draw_state * const state,
                                                                jo_3d_polygon_loop * const loop, jo_3d_light_context * const light,
                                                                jo_3d_clip_context * const clip)
{
    state->ctx = ctx;
    state->near_z = near_z;
    state->w = w;
    light->direction = ctx->light_direction;
    // Computed when a polygon must be clipped (initialized for the compiler: -Wmaybe-uninitialized)
    clip->inverse_pd = 0;
    clip->planes[0] = 0;
    clip->planes[1] = 0;
    clip->planes[2] = 0;
    clip->planes[3] = 0;
    state->right = right;
    state->bottom = bottom;
    state->light = light;
    state->clip = clip;
    loop->vertices = ctx->vertices;
    loop->zlimit = w->zlimit;
    loop->clip_mode = ctx->clip_mode;
    loop->displayed = ctx->displayed_polygon_count;
    loop->previous_z = &ctx->previous_polygon_z;
    loop->state = state;
    loop->light = light;
    loop->palette_light_levels = __jo_3d_palette_light_levels;
    loop->palette_light_stride = __jo_3d_palette_light_stride;
    loop->light_clamp = jo_3d_light_clamp;
    loop->hires = __jo_screen.hires ? 1 : 0;
    loop->mirror = ctx->mirror ? JO_3D_LOOP_MIRRORED : 0;
#ifdef JO_COMPILE_WITH_3D_CEL_SHADING_SUPPORT
    loop->light_bands = jo_3d_light_bands();
#endif
    // (a clipped window (a room seen through a door): the assembly loop drops the polygons out of its rectangle itself.
    // All the polygons of such a window whose depths are spread went through the slow path, drawn as one polygon by the
    // C code: 24 per frame from the walkway over a big room, 33 in a laboratory seen through its door; the master CPU
    // went from 25.5 to 23.8 ms and the slave CPU from 21.7 to 20.1 ms per frame in front of that door)
    loop->window_left = (short)(w->left - w->origin_x);
    loop->window_right = (short)(w->right - w->origin_x);
    loop->window_top = (short)(w->top - w->origin_y);
    loop->window_bottom = (short)(w->bottom - w->origin_y);
    loop->pre_clipping = jo_3d_pre_clipping(w);
}

/** @brief The parameters of the polygon loop that come from the object drawn
 *  @param gouraud_offset The offset to the copy of its gouraud tables (a tint, the tables of the frame), 0: none
 */
static  __jo_force_inline void              jo_3d_set_loop_mesh(jo_3d_cpu_context * const ctx, const jo_3d_polygon_data * const pdata,
                                                                const unsigned int count, jo_vdp1_command * const commands,
                                                                unsigned short * const keys, const unsigned int reserved,
                                                                unsigned int * const used, const unsigned int gouraud_offset,
                                                                jo_3d_draw_state * const state, jo_3d_polygon_loop * const loop,
                                                                jo_3d_light_context * const light, jo_3d_clip_context * const clip)
{
    light->ready = false;
    light->matrix = ctx->matrix;
    light->rotation = ctx->rotation;
    clip->ready = false;
    state->polygons = pdata->polygons;
    state->env_ready = false;
    loop->count = count;
    loop->commands = commands;
    loop->keys = keys;
    loop->used = used;
    loop->reserved = reserved;
    loop->bias = *ctx->depth_bias;
    loop->gouraud_offset = gouraud_offset;
    loop->no_subdivision = JO_3D_SUBDIVISION_NOT_KNOWN;
    JO_ZERO(loop->lit);
}

/** @brief The budget of the subdivisions for the object of the polygon loop, asked by its first polygon spread in depth
 *  @return 1 if the polygons that may need parts for the perspective are drawn as one, 0 otherwise
 *  @remarks The frame nearly full (a room with many polygons near the camera, characters): they stay in the assembly loop,
 *  drawn as one (the C code of the slow path found that for each one of them, see jo_3d_subdivision_level()). Over
 *  __jo_3d_subdivision_budget_more before that, the C code chooses by their depth: see jo_3d_subdivision_spent(). Fewer parts
 *  (see jo_3d_set_fewer_parts()): no part for the perspective, the C code found it for each polygon too
 */
unsigned int __attribute__((noinline, used, externally_visible)) __jo_3d_loop_subdivision_budget(jo_3d_polygon_loop * const k)
{
    k->no_subdivision = *(volatile bool *)JO_CACHE_THROUGH(&__jo_3d_whole_polygons) ||
                        *(volatile bool *)JO_CACHE_THROUGH(&__jo_3d_fewer_parts) ||
                        jo_3d_frame_command_total(k->state->ctx, *k->used) > JO_3D_NEAR_SUBDIVISION_BUDGET ? 1 : 0;
    return (k->no_subdivision);
}

/** @brief The polygons of a mesh that the polygon loop walks next: their vertex indexes (apart, or in the polygons; the loop
 *  finds the polygon of an attribute from the first ones, see jo_3d_loop_polygon())
 *  @return The first vertex indexes (for __jo_3d_polygon_loop())
 */
static  __jo_force_inline const unsigned char *jo_3d_set_loop_range(jo_3d_polygon_loop * const loop, const jo_3d_polygon_data * const pdata,
                                                                  const unsigned int * const indexes, const unsigned int first_polygon,
                                                                  const unsigned int polygon_count)
{
    const unsigned char                     *first;

    if (indexes != JO_NULL)
    {
        first = (const unsigned char *)(indexes + JO_MULT_BY_2(first_polygon));
        loop->index_stride = JO_3D_INDEX_STRIDE;
    }
    else
    {
        first = (const unsigned char *)(pdata->polygons + first_polygon) + JO_3D_POLYGON_INDEX_OFFSET;
        loop->index_stride = JO_3D_POLYGON_STRIDE;
    }
    loop->end = first + polygon_count * loop->index_stride;
    loop->polygons = pdata->polygons + first_polygon;
    loop->attributes = pdata->attributes + first_polygon;
    return (first);
}

/** @brief Check if all the transformed points of an object are out of the screen on the same side (or behind the camera):
 *  none of its polygons is drawn. Stops at the first visible point or as soon as the remaining sides disagree
 *  @param count Points (not 0), all of them just transformed: every code is current
 */
static  __jo_force_inline bool              jo_3d_all_points_outside(const jo_3d_cpu_context * const ctx, const unsigned int count)
{
    const jo_3d_vertex                      *v = ctx->vertices;
    unsigned int                            outside = v[0].zc & (JO_3D_CODE_SCREEN | JO_3D_CODE_NEAR);
    register unsigned int                   i;

    if (outside == 0)
        return (false);
    outside &= v[count - 1].zc;
    for (i = 1; outside != 0 && i + 3 < count - 1; i += 4)
        outside &= v[i].zc & v[i + 1].zc & v[i + 2].zc & v[i + 3].zc;
    for (; outside != 0 && i < count - 1; ++i)
        outside &= v[i].zc;
    return (outside != 0);
}

/** @brief Draw the polygons of an object with the state of a CPU
 *  @param ctx State of the CPU (its matrix is used)
 *  @param commands Reserved commands
 *  @param keys Depth keys of the reserved commands
 *  @param reserved Reserved command count
 *  @param used Commands used (input and output)
 *  @return false if the command table is full
 */
/** @brief Transform the vertices that ranges of polygons of a mesh use, from the first one to the last one (apart from the
 *  code run for each object: see jo_3d_draw_polygons())
 *  @param first_point The first point of the ranges when the caller knows it (the last one: count - 1), 0: searched
 *  @return The number of vertices transformed
 */
static __attribute__((noinline)) unsigned int jo_3d_transform_used_vertices(jo_3d_cpu_context * const ctx, const jo_3d_polygon_data * const pdata,
                                                                            const jo_3d_polygon_range * const range,
                                                                            const jo_3d_polygon_range * const last_range,
                                                                            const unsigned int first_point, const unsigned int count,
                                                                            const jo_vdp1_window * const w, const jo_fixed near_z,
                                                                            const int right, const int bottom)
{
    const unsigned int                      *indexes;
    unsigned int                            i;
    unsigned int                            lo;
    unsigned int                            hi;
    unsigned int                            v;
    const jo_3d_polygon                     *q;
    const jo_3d_polygon                     *q_end;
    jo_3d_vertex                            *base;
    jo_3d_view_position                     *view;

    // A few polygons of the mesh (half of them at most: a part of a cell, the share of a CPU): only the vertices from the
    // first one they use to the last one (the vertices of a model are in the order of its polygons: the 2 CPUs drew
    // parts of the same rooms, each one transformed all their vertices). (More polygons: the search costs more than
    // the vertices it saves, the chunks of a terrain. Fewer points given by the caller: it knows the points
    // of its ranges, not searched: the coarse meshes of a ground, the search saved no vertex and read
    // all their polygons in the slow RAM)
    indexes = jo_3d_indexes_of(pdata);
    lo = count;
    JO_ZERO(hi);
    // (the first point given by the caller: the points of its ranges known (the chunks of the cells, see
    // __jo_3d_draw_ranges_from()), not searched: the search read the 4 vertex indexes of each polygon, out of the cache,
    // 2 % of the time of each CPU in the first person shooter demo)
    if (first_point > 0)
    {
        lo = first_point;
        hi = count - 1;
    }
    else if (indexes != JO_NULL)
    {
        const unsigned int                  *x;
        const unsigned int                  *x_end;

        // (the indexes apart: 2 words per polygon, the first index in the high half)
        for (JO_ZERO(i); range + i < last_range; ++i)
            for (x = indexes + JO_MULT_BY_2(range[i].first), x_end = x + JO_MULT_BY_2(range[i].count); x < x_end; ++x)
            {
                v = JO_DIV_BY_65536(*x);
                lo = JO_MIN(lo, v);
                hi = JO_MAX(hi, v);
                v = *x & JO_3D_INDEX_LOW_MASK;
                lo = JO_MIN(lo, v);
                hi = JO_MAX(hi, v);
            }
    }
    else
    for (JO_ZERO(i); range + i < last_range; ++i)
        for (q = pdata->polygons + range[i].first, q_end = q + range[i].count; q < q_end; ++q)
        {
            v = q->vertices[0];
            lo = JO_MIN(lo, v);
            hi = JO_MAX(hi, v);
            v = q->vertices[1];
            lo = JO_MIN(lo, v);
            hi = JO_MAX(hi, v);
            v = q->vertices[2];
            lo = JO_MIN(lo, v);
            hi = JO_MAX(hi, v);
            v = q->vertices[3];
            lo = JO_MIN(lo, v);
            hi = JO_MAX(hi, v);
        }
    hi = JO_MIN(hi, count - 1);
    if (lo > hi)
        return (0);
    base = ctx->vertices;
    view = ctx->view;
    ctx->vertices = base + lo;
    ctx->view = view + lo;
    jo_3d_transform_vertices(ctx, pdata->points + lo, hi - lo + 1, near_z, JO_3D_WINDOW_CX(w), JO_3D_WINDOW_CY(w), right, bottom);
    ctx->vertices = base;
    ctx->view = view;
    return (hi - lo + 1);
}

#ifdef JO_COMPILE_WITH_DUAL_CPU_SUPPORT
/** @brief Polygons that a CPU takes at once from an object drawn by both CPUs: 1 / this of the ones left, and their most */
# define JO_3D_TAKE_SHARE                    (8)
# define JO_3D_TAKE_MOST                     (8)

/** @brief The object drawn by both CPUs (see __jo_3d_cut_mesh_begin()): read and written without the cache (JO_SHARED()), in lines
 *  of the cache of its own */
typedef struct
{
    unsigned int                            first;      // The polygons left: [first, last[
    unsigned int                            last;
    unsigned int                            taken[2];   // Polygons taken by the master CPU, by the slave CPU
    unsigned int                            wants[2];   // Each CPU wants to take some (a lock for 2 CPUs with
                                                        // reads and writes only: nothing that locks the bus)
    unsigned int                            turn;       // The CPU that goes first when both want to
    unsigned int                            unused;
}                                           jo_3d_cut_mesh;

static jo_3d_cut_mesh                       __jo_3d_cut __attribute__((aligned(JO_SH2_CACHE_LINE_SIZE)));

/** @brief Take the next polygons of the object drawn by both CPUs: the slave CPU from its first ones, the master CPU from its last
 *  ones. The polygons sorted with the one before them (JO_3D_SORT_PREVIOUS) stay with it
 *  @param ctx CPU
 *  @param pdata The object
 *  @param range Output: the polygons taken
 *  @return false if none is left
 */
static bool                                 jo_3d_take_polygons(const jo_3d_cpu_context * const ctx, const jo_3d_polygon_data * const pdata,
                                                                jo_3d_polygon_range * const range)
{
    const unsigned int                      me = ctx->slave ? 1 : 0;
    unsigned int                            first;
    unsigned int                            last;
    unsigned int                            count;
    unsigned int                            cut;

    JO_SHARED(__jo_3d_cut.wants[me]) = 1;
    JO_SHARED(__jo_3d_cut.turn) = 1 - me;
    while (JO_SHARED(__jo_3d_cut.wants[1 - me]) != 0 && JO_SHARED(__jo_3d_cut.turn) != me)
        jo_cpu_pause();
    first = JO_SHARED(__jo_3d_cut.first);
    last = JO_SHARED(__jo_3d_cut.last);
    if (first < last)
    {
        count = JO_MIN(JO_MAX((last - first) / JO_3D_TAKE_SHARE, 1), JO_3D_TAKE_MOST);
        if (ctx->slave)
        {
            for (cut = first + count; cut < last && (pdata->attributes[cut].sort & JO_3D_SORT_MASK) == JO_3D_SORT_PREVIOUS; ++cut)
                ;
            JO_SHARED(__jo_3d_cut.first) = cut;
            last = cut;
        }
        else
        {
            for (cut = last - count; cut > first && (pdata->attributes[cut].sort & JO_3D_SORT_MASK) == JO_3D_SORT_PREVIOUS; --cut)
                ;
            JO_SHARED(__jo_3d_cut.last) = cut;
            first = cut;
        }
        JO_SHARED(__jo_3d_cut.taken[me]) += last - first;
    }
    JO_SHARED(__jo_3d_cut.wants[me]) = 0;
    range->first = (unsigned short)first;
    range->count = (unsigned short)(last - first);
    return (range->count != 0);
}
#endif

/** @brief Transform the points of an object and emit its polygons
 *  @param ctx CPU context
 *  @param pdata Polygon data
 *  @param point_count Number of points to transform (the first ones of pdata)
 *  @param ranges Ranges of polygons to draw (JO_NULL: all the polygons)
 *  @param range_count Number of ranges
 *  @param window Window
 *  @param commands Commands
 *  @param keys Sort keys of the commands
 *  @param reserved Number of commands available
 *  @param used Number of commands used (updated)
 *  @return false if the command table is full
 */

JO_3D_HOT_CODE(13) static bool                                 jo_3d_draw_polygons(jo_3d_cpu_context * const ctx, const jo_3d_polygon_data * const pdata,
                                                                const unsigned int first_point, const unsigned int point_count,
                                                                const jo_3d_polygon_range * const ranges, const int range_count,
                                                                const int window, jo_vdp1_command * const commands,
                                                                unsigned short * const keys, const unsigned int reserved,
                                                                unsigned int * const used)
{
    register unsigned int                   i;
    unsigned int                            count;
    unsigned int                            polygon_count;
    jo_3d_polygon_range                     all_polygons;
    const jo_3d_polygon_range               *range;
    const jo_3d_polygon_range               *last_range;
    jo_vdp1_window                          *w;
    jo_fixed                                near_z;
    jo_fixed                                zlimit;
    int                                     right;
    int                                     bottom;
    const jo_3d_polygon                     *p;
    const jo_3d_polygon_attribute           *a;
    jo_3d_light_context                     light;
    jo_3d_clip_context                      clip;
    jo_3d_draw_state                        state;
    jo_3d_polygon_loop                      loop;
    const unsigned int                      *indexes;
    bool                                    fast;
#ifdef JO_COMPILE_WITH_DUAL_CPU_SUPPORT
    int                                     step;
#endif
#ifdef JO_3D_FINISH_COMMANDS
    bool                                    fog;
    bool                                    finish;
#endif

    count = point_count;
    if (count > ctx->max_vertices)
    {
#ifdef JO_DEBUG
        if (!ctx->slave)
            jo_core_error("Too many vertices (%d), max=%d", count, ctx->max_vertices);
#endif
        count = ctx->max_vertices;
    }
    w = &__jo_vdp1_windows[window];
    ctx->clip_mode = w->clip_mode;
    near_z = *ctx->near_z;
    zlimit = w->zlimit;
    jo_3d_window_size(w, window, &right, &bottom);
    if (ranges == JO_NULL)
    {
        all_polygons.first = 0;
        all_polygons.count = (unsigned short)pdata->polygon_count;
        range = &all_polygons;
        last_range = range + 1;
        polygon_count = all_polygons.count;
    }
    else
    {
        range = ranges;
        last_range = ranges + range_count;
        JO_ZERO(polygon_count);
        for (i = 0; range + i < last_range; ++i)
            polygon_count += range[i].count;
    }
    *ctx->vertice_count += count;
#ifdef JO_COMPILE_WITH_DUAL_CPU_SUPPORT
    // (an object drawn by both CPUs: its polygons are counted when a CPU takes them)
    step = ctx->cut ? 0 : 1;
    if (!ctx->cut)
#endif
        *ctx->polygon_count += polygon_count;
    indexes = jo_3d_indexes_of(pdata);
    // (the exact view space positions of the vertices of the polygons clipped or drawn in parts, see jo_3d_vertex_view())
    ctx->points = pdata->points;
    ctx->point_count = count;
    jo_profile_begin(JO_PROFILE_3D_VERTICES);
    if (ctx->point_ranges != JO_NULL)
        jo_3d_transform_point_ranges(ctx, pdata->points, count, near_z, JO_3D_WINDOW_CX(w), JO_3D_WINDOW_CY(w), right, bottom);
    else if (ctx->parts == JO_NULL && (first_point > 0 || (ranges != JO_NULL && count > 0 && JO_MULT_BY_8(polygon_count) <= pdata->polygon_count * 7 &&
        point_count >= pdata->point_count)))
    {
        const unsigned int                  transformed = jo_3d_transform_used_vertices(ctx, pdata, range, last_range, first_point, count, w, near_z,
                                                                                        right, bottom);

#ifdef JO_TEST_SPAN
        if (!ctx->slave)
        {
            __jo_3d_test_span[0] += transformed;
            __jo_3d_test_span[1] += polygon_count;
            __jo_3d_test_span[2] += count;
        }
#else
        JO_UNUSED_ARG(transformed);
#endif
    }
    else if (ctx->parts == JO_NULL)
    {
#ifdef JO_TEST_SPAN
        if (!ctx->slave)
        {
            __jo_3d_test_span[0] += count;
            __jo_3d_test_span[1] += polygon_count;
            __jo_3d_test_span[2] += count;
        }
#endif
        jo_3d_transform_vertices(ctx, pdata->points, count, near_z, JO_3D_WINDOW_CX(w), JO_3D_WINDOW_CY(w), right, bottom);
    }
    else
        // Each part with its matrix (the bones of a skeleton): its vertices at their place in the buffer, their view space
        // positions too (the parallel array: moved with the vertices, the positions of the vertices of a part behind the
        // near plane or far outside of the screen went at the start of the array, read at their index by the clipping)
        jo_3d_transform_parts(ctx, pdata->points, count, near_z, JO_3D_WINDOW_CX(w), JO_3D_WINDOW_CY(w), right, bottom);
    jo_profile_end(JO_PROFILE_3D_VERTICES);
    jo_profile_count(JO_PROFILE_3D_VERTEX_COUNT, count);
    jo_profile_count(JO_PROFILE_3D_POLYGON_COUNT, polygon_count);
    jo_profile_begin(JO_PROFILE_3D_POLYGONS);
    // Polygons (a clipped polygon can use several commands): the common ones by the assembly loop, the others by
    // __jo_3d_draw_polygon_slow()
    jo_3d_set_loop_view(ctx, w, near_z, right, bottom, &state, &loop, &light, &clip);
    loop.zlimit = zlimit;
    // (a tint: the tinted copy of the gouraud tables of the object, see jo_3d_set_tint(); both loops add the offset. The
    // tinted objects went through the C loop: the characters of a lit room, 19 microseconds per polygon instead of 5)
    ctx->gouraud_offset = ctx->slave ? jo_3d_slave_tint_offset(pdata) : jo_3d_tint_offset(pdata);
    // (no tint: the copy of the tables of this frame, a mesh lit by point lights, see __jo_3d_gouraud_frame_offset)
    if (ctx->gouraud_offset == 0 && __jo_3d_gouraud_frame_offset != JO_NULL)
        ctx->gouraud_offset = __jo_3d_gouraud_frame_offset(pdata);
    jo_3d_set_loop_mesh(ctx, pdata, count, commands, keys, reserved, used, ctx->gouraud_offset, &state, &loop, &light, &clip);
    // (an environment map: the tile of each polygon is chosen by the C loop)
    ctx->environment = jo_3d_environment_of(pdata);
    fast = ctx->front_shift < 0 && ctx->forced_key < 0 && ctx->texture_words == 0 && ctx->environment < 0;
#ifdef JO_3D_FINISH_COMMANDS
    // (the light at the vertices and the fog: put on the commands of the assembly loop, see jo_3d_finish_commands(). All the
    // polygons of these objects went through the C loop, about 4 times slower)
    fog = false;
    finish = false;
#ifdef JO_COMPILE_WITH_3D_SMOOTH_LIGHT_SUPPORT
    ctx->smooth = jo_3d_smooth_light_of(pdata);
    finish = ctx->smooth != JO_NULL;
#endif
#ifdef JO_COMPILE_WITH_3D_FOG_SUPPORT
    // (the polygons beyond the end of the fog dropped by the loop: farther than its depth limit)
    fog = jo_3d_fog_reaches(ctx, count);
    finish = finish || fog;
    if (fog && ctx->fog->cull)
        loop.zlimit = JO_MIN(loop.zlimit, ctx->fog->end - 1);
#endif
    fast = fast && !(finish && pdata->polygon_count > JO_3D_FINISH_MAX_POLYGONS);
#endif
#ifdef JO_COMPILE_WITH_PROFILER_SUPPORT
    if (__jo_profile_pixels)
        fast = false;
#endif
    // (the common-plane rejection of the assembly loop for the whole mesh. Only a full transform guarantees that every
    // outcode is current)
    if (fast && polygon_count >= JO_3D_MESH_REJECTION_POLYGONS && count != 0 && ranges == JO_NULL && first_point == 0 && ctx->parts == JO_NULL &&
        jo_3d_all_points_outside(ctx, count))
        range = last_range;
#ifdef JO_COMPILE_WITH_DUAL_CPU_SUPPORT
    for (; range < last_range; range += step)
#else
    for (; range < last_range; ++range)
#endif
    {
#ifdef JO_COMPILE_WITH_DUAL_CPU_SUPPORT
        // (an object drawn by both CPUs: the next polygons, until none is left)
        if (ctx->cut)
        {
            if (!jo_3d_take_polygons(ctx, pdata, &all_polygons))
                break;
            *ctx->polygon_count += all_polygons.count;
        }
#endif
        p = pdata->polygons + range->first;
        a = pdata->attributes + range->first;
        if (fast)
        {
            const unsigned char             *first;
#ifdef JO_3D_FINISH_COMMANDS
            const unsigned int              before = *used;
#endif

            first = jo_3d_set_loop_range(&loop, pdata, indexes, range->first, range->count);
            if (!__jo_3d_polygon_loop(&loop, first, a))
            {
                ctx->gouraud_offset = 0;
                ctx->environment = -1;
#ifdef JO_COMPILE_WITH_3D_SMOOTH_LIGHT_SUPPORT
                ctx->smooth = JO_NULL;
#endif
                jo_profile_end(JO_PROFILE_3D_POLYGONS);
                return (false);
            }
#ifdef JO_3D_FINISH_COMMANDS
            if (finish)
                jo_3d_finish_commands(ctx, &commands[before], &commands[*used], &loop, first, fog);
#endif
            continue;
        }
#ifdef JO_TEST_PATH_COUNTS
        // (the C loop: the polygons of the range)
        __jo_3d_path_counts[ctx->slave ? 5 : 1][0] += range->count;
#endif
        loop.polygons = p;
        loop.attributes = a;
        for (loop.end = p + range->count; p < (const jo_3d_polygon *)loop.end; ++p, ++a)
            if (!__jo_3d_draw_polygon_slow(&loop, p, a))
            {
                ctx->gouraud_offset = 0;
                ctx->environment = -1;
#ifdef JO_COMPILE_WITH_3D_SMOOTH_LIGHT_SUPPORT
                ctx->smooth = JO_NULL;
#endif
                jo_profile_end(JO_PROFILE_3D_POLYGONS);
                return (false);
            }
    }
    ctx->gouraud_offset = 0;
    ctx->environment = -1;
#ifdef JO_COMPILE_WITH_3D_SMOOTH_LIGHT_SUPPORT
    ctx->smooth = JO_NULL;
#endif
    jo_profile_end(JO_PROFILE_3D_POLYGONS);
#ifdef JO_COMPILE_WITH_PROFILER_SUPPORT
    jo_profile_count(JO_PROFILE_3D_PIXELS, ctx->pixels);
    JO_ZERO(ctx->pixels);
#endif
    return (true);
}

/** @brief Average of 2 x 2 pixels of a texture (RGB 555): transparent when 2 pixels or more are transparent */
JO_LOW_WORK_RAM_CODE
static jo_color                             jo_3d_average_pixels(const jo_color a, const jo_color b, const jo_color c, const jo_color d)
{
    const jo_color                          pixels[4] = {a, b, c, d};
    int                                     r;
    int                                     g;
    int                                     bl;
    int                                     n;
    int                                     k;

    JO_ZERO(r);
    JO_ZERO(g);
    JO_ZERO(bl);
    JO_ZERO(n);
    for (JO_ZERO(k); k < 4; ++k)
    {
        if (pixels[k] == JO_COLOR_Transparent || pixels[k] == JO_VDP1_RGB_END_CODE)
            continue;
        r += pixels[k] & 0x1f;
        g += (pixels[k] >> 5) & 0x1f;
        bl += (pixels[k] >> 10) & 0x1f;
        ++n;
    }
    if (n < 3)
        return (n == 2 ? (jo_color)(JO_COLOR_SATURN_MSB | (r >> 1) | ((g >> 1) << 5) | ((bl >> 1) << 10)) : JO_COLOR_Transparent);
    // (no division: / 4 is a shift, / 3 a product, exact up to 93 = 3 x 31)
    if (n == 4)
        return ((jo_color)(JO_COLOR_SATURN_MSB | (r >> 2) | ((g >> 2) << 5) | ((bl >> 2) << 10)));
    return ((jo_color)(JO_COLOR_SATURN_MSB | ((r * 0x5556) >> 16) | (((g * 0x5556) >> 16) << 5) | (((bl * 0x5556) >> 16) << 10)));
}

/** @brief The color of the table nearest to a color (1 to 15: the color 0 is transparent)
 *  @remarks Only the RGB colors of the table (their bit 15 set): the entries not used by the texture are 0 (see
 *  jo_sprite_add_image_4bits_lut()), the nearest one to a dark average was taken, a transparent pixel in the copy */
static int                                  jo_3d_nearest_lut_color(const jo_color * const lut, const jo_color c)
{
    int                                     best;
    int                                     best_distance;
    int                                     distance;
    int                                     k;
    int                                     dr;
    int                                     dg;
    int                                     db;

    best = 1;
    best_distance = 0x7fffffff;
    for (k = 1; k < 16; ++k)
    {
        if (!(lut[k] & JO_COLOR_SATURN_MSB))
            continue;
        dr = (int)(c & 0x1f) - (int)(lut[k] & 0x1f);
        dg = (int)((c >> 5) & 0x1f) - (int)((lut[k] >> 5) & 0x1f);
        db = (int)((c >> 10) & 0x1f) - (int)((lut[k] >> 10) & 0x1f);
        distance = dr * dr + dg * dg + db * db;
        if (distance < best_distance)
        {
            best_distance = distance;
            best = k;
        }
    }
    return (best);
}

/** @brief The nearest colors of the table already found (see jo_3d_set_texture_mipmaps_4bits()): a power of 2 */
# define JO_3D_LUT_MEMO                     (64)

/** @brief Mean color of the pixels of a texture that are not transparent (see __jo_sprite_mean_color, jo_3d_emit_sliver())
 *  @param pixels RGB pixels
 *  @param count Pixel count
 *  @return The color (its high bit set), 0: all transparent
 */
static  __jo_force_inline void              jo_3d_mean_color_add(const unsigned int color, unsigned int * const sum, unsigned int * const n)
{
    // (the transparent color and the end code of the VDP1)
    if (color == JO_COLOR_Transparent || color == JO_VDP1_RGB_END_CODE)
        return;
    sum[0] += JO_COLOR_SATURN_GET_R(color);
    sum[1] += JO_COLOR_SATURN_GET_G(color);
    sum[2] += JO_COLOR_SATURN_GET_B(color);
    ++*n;
}

JO_LOW_WORK_RAM_CODE
static unsigned short                       jo_3d_mean_color(const jo_color * const pixels, const int count)
{
    unsigned int                            sum[3];
    unsigned int                            n;
    unsigned int                            pair;
    int                                     i;

    JO_ZERO(sum[0]);
    JO_ZERO(sum[1]);
    JO_ZERO(sum[2]);
    JO_ZERO(n);
    JO_ZERO(i);
    if (JO_MOD_POW2((unsigned int)pixels, sizeof(unsigned int)) == 0)
        for (; i + 1 < count; i += 2)
        {
            pair = *(const volatile unsigned int *)(pixels + i);
            jo_3d_mean_color_add(JO_DIV_BY_65536(pair), sum, &n);
            jo_3d_mean_color_add((unsigned short)pair, sum, &n);
        }
    for (; i < count; ++i)
        jo_3d_mean_color_add((unsigned int)pixels[i], sum, &n);
    if (n == 0)
        return (0);
    return ((unsigned short)(0x8000 | ((sum[2] / n) << 10) | ((sum[1] / n) << 5) | (sum[0] / n)));
}

/** @brief The smaller copies of a 16 colors texture (see jo_3d_set_texture_mipmaps()): the average of 2 x 2 pixels (their
 *  colors in the table), the nearest color of the table */
static bool                                 jo_3d_set_texture_mipmaps_4bits(const int sprite_id, jo_3d_texture_mipmaps * const mip,
                                                                        const jo_texture_definition * const texture)
{
    jo_color                                lut[16];
    jo_color                                *levels[3];
    unsigned char                           *packed;
    const unsigned char                     *source;
    const jo_color                          *s;
    jo_color                                c;
    int                                     w;
    int                                     h;
    int                                     level;
    int                                     x;
    int                                     y;
    int                                     id;
    int                                     index;
    unsigned int                            slot;
    jo_color                                memo_color[JO_3D_LUT_MEMO];
    unsigned char                           memo_index[JO_3D_LUT_MEMO];

    // (no color is 0: the opaque colors have their bit 15 set, the transparent one is not searched)
    jo_memset(memo_color, 0, sizeof(memo_color));
    jo_memcpy(lut, (const void *)(JO_VDP1_VRAM + JO_MULT_BY_8(__jo_sprite_lut[sprite_id])), sizeof(lut));
    // (the end codes of the texture: transparent, the copies don't use their color, they have end codes too)
    if (__jo_sprite_end_codes[sprite_id])
        lut[JO_VDP1_4BITS_END_CODE] = JO_COLOR_Transparent;
    source = (const unsigned char *)(JO_VDP1_VRAM + JO_MULT_BY_8(texture->adr));
    w = texture->width;
    h = texture->height;
    // The texture in RGB (the colors of the table, 0: transparent)
    levels[0] = (jo_color *)jo_malloc(w * h * sizeof(jo_color));
    levels[1] = JO_NULL;
    levels[2] = JO_NULL;
    if (levels[0] == JO_NULL)
        return (false);
    for (JO_ZERO(y); y < h; ++y)
        for (JO_ZERO(x); x < w; ++x)
        {
            index = (source[(y * w + x) >> 1] >> ((x & 1) ? 0 : 4)) & 0xf;
            levels[0][y * w + x] = index == 0 ? JO_COLOR_Transparent : lut[index];
        }
    __jo_sprite_mean_color[sprite_id] = jo_3d_mean_color(levels[0], w * h);
    for (level = 1; level <= 2; ++level)
    {
        if (JO_MOD_POW2(w / 2, 8) != 0 || h < 2)
            break;
        levels[level] = (jo_color *)jo_malloc((w / 2) * (h / 2) * sizeof(jo_color));
        packed = (unsigned char *)jo_malloc((w / 2) * (h / 2) / 2);
        if (levels[level] == JO_NULL || packed == JO_NULL)
        {
            if (packed != JO_NULL)
                jo_free(packed);
            break;
        }
        jo_memset(packed, 0, (w / 2) * (h / 2) / 2);
        for (JO_ZERO(y); y < h / 2; ++y)
            for (JO_ZERO(x); x < w / 2; ++x)
            {
                s = levels[level - 1] + (y * 2) * w + x * 2;
                c = jo_3d_average_pixels(s[0], s[1], s[w], s[w + 1]);
                levels[level][y * (w / 2) + x] = c;
                if (c == JO_COLOR_Transparent)
                    JO_ZERO(index);
                else
                {
                    // (the averages repeat: the nearest color of each one found once, the search of the table took 0.5 s of
                    // the loading of a level)
                    slot = (c ^ (c >> 6) ^ (c >> 11)) & (JO_3D_LUT_MEMO - 1);
                    if (memo_color[slot] != c)
                    {
                        memo_color[slot] = c;
                        memo_index[slot] = (unsigned char)jo_3d_nearest_lut_color(lut, c);
                    }
                    index = memo_index[slot];
                }
                packed[(y * (w / 2) + x) >> 1] |= (unsigned char)(index << ((x & 1) ? 0 : 4));
            }
        w /= 2;
        h /= 2;
        id = __jo_sprite_add_4bits(packed, (unsigned short)w, (unsigned short)h, __jo_sprite_lut[sprite_id]);
        jo_free(packed);
        if (level == 1)
            mip->first = id;
        // The 2 copies must follow each other
        if (id < 0 || id != mip->first + level - 1)
            break;
        if (__jo_sprite_end_codes[sprite_id])
            jo_sprite_add_end_codes(id);
        mip->levels = level;
    }
    for (level = 0; level <= 2; ++level)
        if (levels[level] != JO_NULL)
            jo_free(levels[level]);
    jo_3d_mipmap_limits(mip, texture);
    return (mip->levels != 0);
}

/** @brief Make the smaller copies of a texture (see jo_3d_set_texture_mipmaps()) */
static bool                                 jo_3d_make_texture_mipmaps(const int sprite_id)
{
    jo_3d_texture_mipmaps                   *mip;
    const jo_texture_definition             *texture;
    const jo_color                          *source;
    jo_color                                *levels[3];
    jo_img                                  img;
    int                                     w;
    int                                     h;
    int                                     level;
    int                                     x;
    int                                     y;
    int                                     id;
    const jo_color                          *s;

    if (sprite_id < 0 || sprite_id >= JO_MAX_SPRITE)
        return (false);
    if (__jo_3d_mipmaps[sprite_id] != JO_NULL && __jo_3d_mipmaps[sprite_id]->levels != 0)
        return (true);
    if (__jo_sprite_pic[sprite_id].color_mode != JO_VDP1_TEXTURE_SIZE_SHIFT_16_COLORS &&
        __jo_sprite_pic[sprite_id].color_mode != JO_VDP1_TEXTURE_SIZE_SHIFT_32K_COLORS)
        return (false);
    // (16 colors without a table: their colors are chosen when they are drawn, no mean of the colors for the copies)
    if (__jo_sprite_pic[sprite_id].color_mode == JO_VDP1_TEXTURE_SIZE_SHIFT_16_COLORS && __jo_sprite_lut[sprite_id] == 0)
        return (false);
    // (the entry given back by jo_3d_update_texture_flags() when no copy is made)
    if ((mip = jo_3d_mipmaps_for_write(sprite_id)) == JO_NULL)
        return (false);
    texture = &__jo_sprite_def[sprite_id];
    // A 16 colors texture: its copies with the same table
    if (__jo_sprite_pic[sprite_id].color_mode == JO_VDP1_TEXTURE_SIZE_SHIFT_16_COLORS)
        return (jo_3d_set_texture_mipmaps_4bits(sprite_id, mip, texture));
    // RGB textures
    source = (const jo_color *)(JO_VDP1_VRAM + JO_MULT_BY_8(texture->adr));
    levels[0] = (jo_color *)source;
    levels[1] = JO_NULL;
    levels[2] = JO_NULL;
    w = texture->width;
    h = texture->height;
    __jo_sprite_mean_color[sprite_id] = jo_3d_mean_color(source, w * h);
    for (level = 1; level <= 2; ++level)
    {
        // The width of a texture is a multiple of 8 pixels
        if (JO_MOD_POW2(w / 2, 8) != 0 || h < 2)
            break;
        levels[level] = (jo_color *)jo_malloc((w / 2) * (h / 2) * sizeof(jo_color));
        if (levels[level] == JO_NULL)
            break;
        for (JO_ZERO(y); y < h / 2; ++y)
            for (JO_ZERO(x); x < w / 2; ++x)
            {
                s = levels[level - 1] + (y * 2) * w + x * 2;
                levels[level][y * (w / 2) + x] = jo_3d_average_pixels(s[0], s[1], s[w], s[w + 1]);
            }
        w /= 2;
        h /= 2;
        img.width = w;
        img.height = h;
        img.data = levels[level];
        id = jo_sprite_add(&img);
        if (level == 1)
            mip->first = id;
        // The 2 copies must follow each other
        if (id < 0 || id != mip->first + level - 1)
            break;
        if (__jo_sprite_end_codes[sprite_id])
            jo_sprite_add_end_codes(id);
        mip->levels = level;
    }
    if (levels[1] != JO_NULL)
        jo_free(levels[1]);
    if (levels[2] != JO_NULL)
        jo_free(levels[2]);
    jo_3d_mipmap_limits(mip, texture);
    return (mip->levels != 0);
}

JO_LOW_WORK_RAM_CODE
bool                                        jo_3d_set_texture_mipmaps(const int sprite_id)
{
    bool                                    result;

    if (sprite_id < 0 || sprite_id >= JO_MAX_SPRITE)
        return (false);
#ifdef JO_DEBUG
    if (__JO_SPRITE_IS_MISSING(sprite_id))
        return (false);
#endif
    result = jo_3d_make_texture_mipmaps(sprite_id);
    jo_3d_update_texture_flags(sprite_id);
    return (result);
}

bool                                        jo_3d_set_texture_mipmap_copies(const int sprite_id, const int half_id, const int levels)
{
    jo_3d_texture_mipmaps                   *mip;
    const jo_texture_definition             *texture;
    const jo_texture_definition             *copy;
    int                                     level;

    if (sprite_id < 0 || sprite_id >= JO_MAX_SPRITE || levels < 1 || levels > 2 || half_id <= sprite_id ||
        half_id + levels - 1 > jo_get_last_sprite_id())
        return (false);
#ifdef JO_DEBUG
    if (__JO_SPRITE_IS_MISSING(sprite_id))
        return (false);
#endif
    if (__jo_3d_mipmaps[sprite_id] != JO_NULL && __jo_3d_mipmaps[sprite_id]->levels != 0)
        return (false);
    // The copies: the same color mode, half and quarter size (as made by jo_3d_set_texture_mipmaps())
    texture = &__jo_sprite_def[sprite_id];
    for (level = 1; level <= levels; ++level)
    {
        copy = &__jo_sprite_def[half_id + level - 1];
        if (__jo_sprite_pic[half_id + level - 1].color_mode != __jo_sprite_pic[sprite_id].color_mode ||
            copy->width != (texture->width >> level) || copy->height != (texture->height >> level))
            return (false);
    }
    if ((mip = jo_3d_mipmaps_for_write(sprite_id)) == JO_NULL)
        return (false);
    mip->first = (unsigned short)half_id;
    mip->levels = (unsigned char)levels;
    jo_3d_mipmap_limits(mip, texture);
    jo_3d_update_texture_flags(sprite_id);
    return (true);
}

bool                                        jo_3d_mesh_draw_points_ranges(const jo_3d_mesh * const mesh, const jo_3d_polygon_range * const points,
                                                                          const int point_range_count, const jo_3d_polygon_range * const ranges,
                                                                          const int range_count)
{
    bool                                    result;

    __jo_3d_master.point_ranges = points;
    __jo_3d_master.point_range_count = point_range_count;
    result = __jo_3d_draw_ranges(&mesh->data, mesh->data.point_count, ranges, range_count);
    __jo_3d_master.point_ranges = JO_NULL;
    __jo_3d_master.point_range_count = 0;
    return (result);
}

void                                        jo_3d_set_front_layer(const int shift)
{
    __jo_3d_master.front_shift = shift;
}

bool                                        __jo_3d_draw_parts(const jo_3d_polygon_data * const pdata, const jo_3d_part * const parts,
                                                               const int part_count)
{
    bool                                    result;

    __jo_3d_master.parts = parts;
    __jo_3d_master.part_count = part_count;
    result = __jo_3d_draw_ranges(pdata, pdata->point_count, JO_NULL, 0);
    __jo_3d_master.parts = JO_NULL;
    __jo_3d_master.part_count = 0;
    return (result);
}


bool                                        __jo_3d_draw_ranges(const jo_3d_polygon_data * const pdata, const unsigned int point_count,
                                                                const jo_3d_polygon_range * const ranges, const int range_count)
{
    return (__jo_3d_draw_ranges_from(pdata, 0, point_count, ranges, range_count));
}

const jo_3d_polygon_data                    *(*__jo_3d_master_polygon_filter)(const jo_3d_polygon_data * const pdata) = JO_NULL;
unsigned short                              (*__jo_3d_gouraud_frame_offset)(const jo_3d_polygon_data * const pdata) = JO_NULL;
const unsigned short                        *(*__jo_3d_light_details)(const jo_3d_polygon * const polygons) = JO_NULL;
unsigned int                                __jo_3d_light_detail_generation = 0;
const jo_color                              *(*__jo_3d_light_detail_grid)(const unsigned int detail, const int parts) = JO_NULL;

#ifdef JO_COMPILE_WITH_3D_CEL_SHADING_SUPPORT
/** @brief The polygon data drawn last by the master CPU (see __jo_3d_draw_ranges_from()): its vertices are those of the
 *  CPU. Cleared by jo_3d_draw_outline(): an object not drawn after it (out of the view) has no outline */
static const jo_3d_polygon_data             *__jo_3d_outline_last_drawn = JO_NULL;
#endif

#ifdef JO_COMPILE_WITH_DUAL_CPU_SUPPORT
struct jo_3d_batch_data;
static struct jo_3d_batch_data              *jo_3d_kept_view_get(const unsigned int point_count);
static bool                                 jo_3d_batch_mesh(jo_3d_cpu_context * const ctx, struct jo_3d_batch_data * const batch,
                                                             const jo_3d_polygon_data * const pdata, jo_vdp1_command * const commands,
                                                             unsigned short * const keys, const unsigned int reserved,
                                                             unsigned int * const used);
#endif

JO_3D_HOT_CODE(02) bool                                        __jo_3d_draw_ranges_from(const jo_3d_polygon_data * pdata, const unsigned int first_point,
                                                                     const unsigned int point_count,
                                                                     const jo_3d_polygon_range * const ranges, const int range_count)
{
    jo_vdp1_command                         *commands;
    unsigned short                          *keys;
    unsigned int                            reserved;
    unsigned int                            used;
    bool                                    result;
#ifdef JO_COMPILE_WITH_DUAL_CPU_SUPPORT
    struct jo_3d_batch_data                 *kept;
#endif

#ifdef JO_COMPILE_WITH_3D_CEL_SHADING_SUPPORT
    // (its vertices: those of the master CPU until the next object, see jo_3d_draw_outline())
    __jo_3d_outline_last_drawn = pdata;
#endif
    if (__jo_3d_master_polygon_filter != JO_NULL && (pdata = __jo_3d_master_polygon_filter(pdata)) == JO_NULL)
        return (true);
    __jo_3d_master.matrix = JO_3D_CURRENT_MATRIX;
    __jo_3d_master.previous_attribute = JO_NULL;
    commands = __jo_vdp1_reserve_commands(JO_3D_RESERVE_ALL_COMMANDS, &keys, &reserved);
    JO_ZERO(used);
#ifdef JO_COMPILE_WITH_DUAL_CPU_SUPPORT
    // (all the polygons of the object, with the view of the object before it: see jo_3d_kept_view)
    if (ranges == JO_NULL && first_point == 0 && point_count == pdata->point_count && !__jo_3d_master.cut &&
        (kept = jo_3d_kept_view_get(point_count)) != JO_NULL)
        result = jo_3d_batch_mesh(&__jo_3d_master, kept, pdata, commands, keys, reserved, &used);
    else
#endif
        result = jo_3d_draw_polygons(&__jo_3d_master, pdata, first_point, point_count, ranges, range_count, __jo_vdp1_current_window, commands, keys,
                                     reserved, &used);
    if (used == 0)
        jo_3d_not_drawn(&__jo_3d_master, pdata);
    // (when the command table is full, the commands were committed by jo_3d_emit_polygon())
    if (result)
        __jo_vdp1_commit_commands(used);
    return (result);
}

/** @brief The foot of a standing sprite in the view space, its depth first: the division of the projection is done by the
 *  division unit while x and y are computed (see jo_3d_standing_sprite_points())
 *  @param m Matrix
 *  @param in Foot (world)
 *  @param v Output: the foot in the view space
 *  @param k Output: the projection distance / the depth (when it is not too near)
 *  @param pd Projection distance (of the CPU that draws)
 *  @return false if it is too near (or behind the camera): k is not computed
 */
static  __jo_force_inline bool              jo_3d_standing_sprite_foot(jo_fixed (* const m)[3], const jo_pos3D_fixed * const in,
                                                                       jo_pos3D_fixed * const v, jo_fixed * const k, const jo_fixed pd)
{
    jo_fixed                                columns[3][3];

    jo_3d_get_columns(m, columns);
    v->z = jo_fixed_dot((const jo_fixed *)in, columns[2]) + m[3][2];
    if (v->z < JO_FIXED_8)
        return (false);
    jo_fixed_div_start(pd, v->z);
    v->x = jo_fixed_dot((const jo_fixed *)in, columns[0]) + m[3][0];
    v->y = jo_fixed_dot((const jo_fixed *)in, columns[1]) + m[3][1];
    *k = jo_fixed_div_result();
    return (true);
}

/** @brief A product of the projection of a standing sprite, bounded (a foot near the camera but far to the side gave a
 *  product over 32767 that wrapped: the test of the screen passed, a sprite was drawn at a wrong place)
 */
static  __jo_force_inline jo_fixed          jo_3d_standing_sprite_mult(const jo_fixed a, const jo_fixed b)
{
    long long                               r;

    r = ((long long)a * b) >> 16;
    return ((jo_fixed)(r > 0x3FFFFFFF ? 0x3FFFFFFF : r < -0x3FFFFFFF ? -0x3FFFFFFF : r));
}

/** @brief Corners of a standing sprite on the screen (see jo_3d_draw_standing_sprite())
 *  @param v Position of the foot in the view space
 *  @param k The projection distance / its depth (see jo_3d_standing_sprite_foot())
 *  @param points Output: A top left, B top right, C bottom right, D bottom left (from the center of the window)
 *  @param width_on_screen Output: width on the screen (whole pixels, for the smaller copy of the texture)
 *  @param height_on_screen Output: height on the screen (whole pixels)
 *  @return false if it is not drawn (behind the camera, outside of the screen or too near)
 */
static  __jo_force_inline bool              jo_3d_standing_sprite_points(const jo_pos3D_fixed * const v, const jo_fixed k, const jo_fixed width,
                                                                         const jo_fixed height, const jo_fixed sway, const bool flip,
                                                                         jo_pos2D_fixed * const points, int * const width_on_screen,
                                                                         int * const height_on_screen)
{
    jo_fixed                                sx;
    jo_fixed                                sy;
    jo_fixed                                w;
    jo_fixed                                h;
    jo_fixed                                s;

    // Projection of the foot, size on the screen
    h = jo_3d_standing_sprite_mult(height, k);
    w = jo_3d_standing_sprite_mult(width, k) >> 1;
    sx = jo_3d_standing_sprite_mult(v->x, k);
    sy = jo_3d_standing_sprite_mult(v->y, k);
    // Outside of the screen
    if (sx + w < -jo_int2fixed(__jo_screen.width_2) || sx - w > jo_int2fixed(__jo_screen.width_2) ||
        sy < -jo_int2fixed(__jo_screen.height_2) || sy - h > jo_int2fixed(__jo_screen.height_2))
        return (false);
    // The camera is in the sprite: a huge sprite would hide the whole view (and cost a lot of VDP1 time): not drawn.
    // (a plant near the camera stays: it disappeared when the player came close to it)
    if (h > jo_int2fixed(__jo_screen.height * 2) || w > jo_int2fixed(__jo_screen.width))
        return (false);
    s = jo_fixed_mult(sway, k);
    // A: top left, B: top right, C: bottom right, D: bottom left (the sway moves the top)
    points[flip ? 1 : 0].x = sx - w + s;
    points[flip ? 1 : 0].y = sy - h;
    points[flip ? 0 : 1].x = sx + w + s;
    points[flip ? 0 : 1].y = sy - h;
    points[flip ? 3 : 2].x = sx + w;
    points[flip ? 3 : 2].y = sy;
    points[flip ? 2 : 3].x = sx - w;
    points[flip ? 2 : 3].y = sy;
    *width_on_screen = jo_fixed2int(w) * 2;
    *height_on_screen = jo_fixed2int(h);
    return (true);
}

/*
** Fade of the far standing sprites (see jo_3d_set_sprite_fade()): their 16 colors in a bank of the color RAM, the color
** calculation bits of the sprites (bits 12 and 11 of a palette pixel, sprite type 3) give the ratio of their mix with the
** screens of the VDP2 under them, by distance. The VDP2 mixes each pixel once, at the display: no edge, no line drawn twice
*/

/** @brief The distances of the fade: its start and the step of a level (jo_fixed, the step 0: no fade) */
typedef struct
{
    jo_fixed                                start;
    jo_fixed                                levels_per_unit;
}                                           jo_3d_fade;

static jo_3d_fade                           __jo_3d_fade = {0, 0};
static int                                  __jo_3d_fade_levels = JO_3D_FADE_LEVELS;

void                                        jo_3d_set_fade_levels(const int levels)
{
    __jo_3d_fade_levels = levels > JO_3D_FADE_LEVELS ? JO_3D_FADE_FINE_LEVELS : JO_3D_FADE_LEVELS;
    jo_vdp2_set_sprite_fine_blend(levels > JO_3D_FADE_LEVELS);
}

int                                         jo_3d_get_fade_levels(void)
{
    return (__jo_3d_fade_levels);
}

/** @brief The fade of a range of distances (see jo_3d_set_fade_distances()) */
static void                                 jo_3d_fade_set(jo_3d_fade * const fade, const jo_fixed start, const jo_fixed end)
{
    fade->start = start;
    // (JO_3D_FADE_LEVELS levels from start to end: the level of a depth is 1 + its distance after start times this)
    fade->levels_per_unit = end > start ? jo_fixed_div(jo_int2fixed(__jo_3d_fade_levels), end - start) : 0;
}

void                                        jo_3d_set_fade_distances(const jo_fixed start, const jo_fixed end)
{
    jo_3d_fade_set(&__jo_3d_fade, start, end);
}

bool                                        jo_3d_set_sprite_fade(const int sprite_id, const jo_palette * const palette, const int bank)
{
    int                                     k;
    int                                     n;
    const unsigned short                    *lut;

    if (sprite_id < 0 || sprite_id >= JO_MAX_SPRITE)
        return (false);
#ifdef JO_DEBUG
    if (__JO_SPRITE_IS_MISSING(sprite_id))
        return (false);
#endif
    // (the sprite forgotten: its bank 0)
    for (JO_ZERO(k); k < __jo_3d_fade_sprite_count && __jo_3d_fade_sprites[k].sprite != sprite_id; ++k)
        ;
    if (palette == JO_NULL || palette->data == JO_NULL || bank <= 0)
    {
        if (k < __jo_3d_fade_sprite_count)
            __jo_3d_fade_sprites[k] = __jo_3d_fade_sprites[--__jo_3d_fade_sprite_count];
        return (true);
    }
    // A 16 colors texture with its table only (its colors copied in the bank)
    if (__jo_sprite_pic[sprite_id].color_mode != JO_VDP1_TEXTURE_SIZE_SHIFT_16_COLORS || __jo_sprite_lut[sprite_id] == 0 ||
        bank >= 16 || (k >= __jo_3d_fade_sprite_count && __jo_3d_fade_sprite_count >= JO_3D_FADE_SPRITES))
        return (false);
    // (the color c of the bank is the color index bank * 16 + c of the palette: its data[bank * 16 + c - 1], see
    // jo_create_palette(); the color 0 is transparent, not written)
    lut = (const unsigned short *)(JO_VDP1_VRAM + JO_MULT_BY_8(__jo_sprite_lut[sprite_id]));
    for (n = 1; n < 16; ++n)
        palette->data[bank * 16 + n - 1] = lut[n];
    if (k >= __jo_3d_fade_sprite_count)
        ++__jo_3d_fade_sprite_count;
    __jo_3d_fade_sprites[k].sprite = (short)sprite_id;
    __jo_3d_fade_sprites[k].bank = (unsigned short)(palette->id * 256 + bank * 16);
    return (true);
}

/** @brief The attribute of a standing sprite that fades: its colors in their bank, the level of its depth (see
 *  jo_3d_set_sprite_fade())
 *  @param sprite_id The sprite (not its smaller copy: the attribute has its texture)
 *  @param z Depth of the sprite
 */
static  __jo_force_inline void              jo_3d_fade_attribute(jo_vdp1_sprite_attribute * const attr, const jo_3d_fade * const fade,
                                                                 const int sprite_id, const jo_fixed z)
{
    int                                     k;
    int                                     level;
    int                                     max;

    if (fade->levels_per_unit == 0 || z <= fade->start || __jo_3d_fade_sprite_count == 0 || __jo_screen.hires)
        return;
    for (JO_ZERO(k); k < __jo_3d_fade_sprite_count; ++k)
        if (__jo_3d_fade_sprites[k].sprite == sprite_id)
            break;
    if (k >= __jo_3d_fade_sprite_count)
        return;
    level = 1 + jo_fixed2int(jo_fixed_mult(z - fade->start, fade->levels_per_unit));
    // (set by the master CPU: read without the cache of the slave CPU)
    max = *(volatile int *)JO_CACHE_THROUGH(&__jo_3d_fade_levels);
    if (level > max)
        level = max;
    // (a palette pixel: no gouraud, the VDP1 shades the RGB pixels only)
    attr->draw_mode = (unsigned short)((attr->draw_mode & ~(JO_VDP1_COLOR_MODE_MASK | JO_VDP1_COLOR_CALC_GOURAUD)) |
                                       JO_VDP1_COLOR_MODE_16_BANK);
    attr->color = (unsigned short)(__jo_3d_fade_sprites[k].bank | (level << JO_3D_FADE_LEVEL_SHIFT));
}

#ifdef JO_COMPILE_WITH_DUAL_CPU_SUPPORT

/*
** 3D on the slave CPU: the slave CPU draws objects with its own state (matrix, transformed vertices, commands), at the
** same time as the master CPU. Its commands are added to the frame by jo_3d_slave_end()
*/

/* (the commands of the slave CPU are added to the frame of the master CPU: 40 commands of the frame stay for the master
** CPU, 960 by default; 34 bytes each in the high work RAM. The points: 16 bytes each. See jo_engine_makefile) */
# define JO_3D_SLAVE_ROOM_FOR_MASTER        (40)
#ifndef JO_3D_SLAVE_MAX_COMMANDS
# define JO_3D_SLAVE_MAX_COMMANDS           (JO_VDP1_MAX_COMMANDS - JO_3D_SLAVE_ROOM_FOR_MASTER)
#endif
#ifndef JO_3D_SLAVE_MAX_VERTICES
# define JO_3D_SLAVE_MAX_VERTICES           (1024)
#endif
_Static_assert(JO_3D_SLAVE_MAX_COMMANDS >= 16 && JO_3D_SLAVE_MAX_COMMANDS <= JO_VDP1_MAX_COMMANDS - JO_3D_SLAVE_ROOM_FOR_MASTER,
               "JO_3D_SLAVE_MAX_COMMANDS: 16 to JO_VDP1_MAX_COMMANDS - 40");
_Static_assert(JO_3D_SLAVE_MAX_VERTICES >= 64 && JO_3D_SLAVE_MAX_VERTICES <= 65535, "JO_3D_SLAVE_MAX_VERTICES: 64 to 65535");

static jo_vdp1_command                      __jo_3d_slave_commands[JO_3D_SLAVE_MAX_COMMANDS] __attribute__((aligned(4)));
static unsigned short                       __jo_3d_slave_keys[JO_3D_SLAVE_MAX_COMMANDS] __attribute__((aligned(4)));
static unsigned int                         __jo_3d_slave_last_command_count;
static jo_3d_vertex                         __jo_3d_slave_vertices[JO_3D_SLAVE_MAX_VERTICES] JO_3D_HOT_DATA(04);
static jo_3d_view_position                  __jo_3d_slave_view[JO_3D_SLAVE_MAX_VERTICES];
# define JO_3D_SLAVE_MATRIX_STACK_DEPTH     (4)
static jo_3d_matrix                         __jo_3d_slave_matrix[JO_3D_SLAVE_MATRIX_STACK_DEPTH] JO_3D_HOT_DATA(01);
static int                                  __jo_3d_slave_matrix_level JO_3D_HOT_DATA(01);
static int                                  __jo_3d_slave_depth_bias JO_3D_HOT_DATA(01);
static int                                  __jo_3d_slave_guard_band JO_3D_HOT_DATA(01);
/** @brief The projection distance and the near clipping distance of the slave CPU (the ones of the master CPU at
 *  jo_3d_slave_begin(): the master CPU changes them while the slave CPU draws, for instance to draw in the transparency layer) */
static jo_fixed                             __jo_3d_slave_projection_distance JO_3D_HOT_DATA(01);
static jo_fixed                             __jo_3d_slave_near_z JO_3D_HOT_DATA(01);
static jo_pos3D_fixed                       __jo_3d_slave_light_direction JO_3D_HOT_DATA(01);
static int                                  __jo_3d_slave_window;
static unsigned short                       __jo_3d_slave_polygon_count JO_3D_HOT_DATA(01);
static unsigned short                       __jo_3d_slave_vertice_count JO_3D_HOT_DATA(01);
static unsigned short                       __jo_3d_slave_displayed_polygon_count;
/** @brief The sprite attributes of the master CPU at jo_3d_slave_begin() (it changes them while the slave CPU draws) */
static jo_sprite_attributes                 __jo_3d_slave_sprite_attributes;
/** @brief The fade of the standing sprites of the slave CPU (the one of the master CPU at jo_3d_slave_begin()) */
static jo_3d_fade                           __jo_3d_slave_fade;
#ifdef JO_COMPILE_WITH_3D_FOG_SUPPORT
/** @brief The fog of the slave CPU (the one of the master CPU at jo_3d_slave_begin()) */
static jo_3d_fog                            __jo_3d_slave_fog;
#endif
static jo_3d_cpu_context                    __jo_3d_slave JO_3D_HOT_CONTEXT(0) = {__jo_3d_slave_vertices, JO_3D_SLAVE_MAX_VERTICES, __jo_3d_slave_view, __jo_3d_slave_matrix[0],
                                                             JO_3D_NO_PREVIOUS_KEY, -1,
                                                             &__jo_3d_slave_depth_bias, 0, 0, JO_3D_CLIP_GOURAUD_TABLES,
                                                             &__jo_3d_slave_polygon_count, &__jo_3d_slave_vertice_count,
                                                             &__jo_3d_slave_displayed_polygon_count, true, false, 0, JO_NULL, 0, -1,
                                                             &__jo_3d_slave_guard_band, &__jo_3d_slave_light_direction, 0, 0, 0, 0, -1, JO_NULL,
                                                             JO_NULL, 0, &__jo_3d_slave_projection_distance, &__jo_3d_slave_near_z,
#ifdef JO_COMPILE_WITH_3D_FOG_SUPPORT
                                                             &__jo_3d_slave_fog, 0, 0,
#endif
#ifdef JO_COMPILE_WITH_3D_SMOOTH_LIGHT_SUPPORT
                                                             JO_NULL, 0, 0,
#endif
                                                             0, 0, JO_NULL, 0, JO_NULL, JO_NULL, false, false, JO_NULL, 0, false,
#ifdef JO_COMPILE_WITH_DUAL_CPU_SUPPORT
                                                             false
#endif
                                                            };

/** @brief A job of the slave CPU: the end of the copy of its commands by its DMA controller (the next job draws in the
 *  same table) */
static void                                 jo_3d_slave_wait_copy_job(void *argument)
{
    (void)argument;
    jo_dma_wait();
}

#ifdef JO_DEBUG
/** @brief Between jo_3d_slave_begin() and jo_3d_slave_end() (JO_DEBUG: a missing jo_3d_slave_end() lost the commands of
 *  the slave CPU, the next jo_3d_slave_begin() started them again) */
static bool                                 __jo_3d_slave_open = false;
#endif

void                                        jo_3d_slave_begin(void)
{
#ifdef JO_DEBUG
    if (__jo_3d_slave_open)
        jo_core_error("jo_3d_slave_end() missing");
    __jo_3d_slave_open = true;
#endif
    // (a second job of the slave CPU in the frame (a split screen): its commands of the first job are still copied by its
    // DMA controller; its next drawings overwrite them: it waits for the end of the copy first)
    if (__jo_3d_slave_copy_started)
        __jo_core_add_slave_job(jo_3d_slave_wait_copy_job, JO_NULL);
    jo_memcpy(__jo_3d_slave_matrix[0], JO_3D_CURRENT_MATRIX, sizeof(jo_3d_matrix));
    __jo_3d_slave_matrix_level = 0;
    __jo_3d_slave.matrix = __jo_3d_slave_matrix[0];
    __jo_3d_slave_depth_bias = __jo_vdp1_depth_bias;
    // (the master CPU changes them while the slave CPU draws: for instance the guard band of the weapon)
    __jo_3d_slave_guard_band = __jo_3d_guard_band;
    __jo_3d_slave_projection_distance = __jo_vdp1_projection_distance;
    __jo_3d_slave_near_z = __jo_vdp1_near_z;
    __jo_3d_slave_light_direction = __jo_3d_light_direction;
    __jo_3d_slave_window = __jo_vdp1_current_window;
    __jo_3d_slave_view_rect = __jo_3d_view_rect;
    __jo_3d_slave_sprite_attributes = __jo_sprite_attributes;
    __jo_3d_slave_fade = __jo_3d_fade;
#ifdef JO_COMPILE_WITH_3D_FOG_SUPPORT
    __jo_3d_slave_fog = __jo_3d_fog;
#endif
    __jo_3d_slave.previous_polygon_z = JO_3D_NO_PREVIOUS_KEY;
    __jo_3d_slave.forced_key = -1;
    __jo_3d_slave_tint = 0;
    // The last gouraud tables of the set of this frame (the first job of the frame; the next ones take the tables after)
    if (!__jo_3d_slave_tables_taken)
    {
        __jo_3d_slave_tables_taken = true;
        __jo_3d_slave.clip_table_first = __jo_3d_clip_table_base + JO_3D_CLIP_GOURAUD_TABLES - 1;
        __jo_3d_slave.clip_table_count = 0;
        *(volatile unsigned int *)JO_CACHE_THROUGH(&__jo_3d_clip_tables_used[1]) = 0;
        __jo_3d_slave.cell_block_first = __jo_3d_cell_block_base + JO_3D_CELL_SET_BYTES;
        __jo_3d_slave.cell_block_count = 0;
        *(volatile unsigned int *)JO_CACHE_THROUGH(&__jo_3d_cell_blocks_used[1]) = 0;
#ifdef JO_COMPILE_WITH_3D_FOG_SUPPORT
        __jo_3d_slave.fog_table_first = __jo_3d_fog_table_base + __jo_3d_fog_tables_per_frame - 1;
        __jo_3d_slave.fog_table_count = 0;
        *(volatile unsigned int *)JO_CACHE_THROUGH(&__jo_3d_fog_tables_used[1]) = 0;
#endif
#ifdef JO_COMPILE_WITH_3D_SMOOTH_LIGHT_SUPPORT
        __jo_3d_slave.smooth_table_first = __jo_3d_smooth_table_base + __jo_3d_smooth_tables_per_frame - 1;
        __jo_3d_slave.smooth_table_count = 0;
        *(volatile unsigned int *)JO_CACHE_THROUGH(&__jo_3d_smooth_tables_used[1]) = 0;
#endif
    }
    JO_ZERO(__jo_3d_slave_command_count);
    JO_ZERO(__jo_3d_slave_polygon_count);
    JO_ZERO(__jo_3d_slave_vertice_count);
    JO_ZERO(__jo_3d_slave_displayed_polygon_count);
}

jo_fixed                                    (*__jo_3d_slave_current_matrix(void))[3]
{
    return (__jo_3d_slave.matrix);
}

void                                        jo_3d_slave_select_window(const int window)
{
    __jo_3d_slave_window = window;
}

void                                        jo_3d_slave_reflect_matrix(const jo_pos3D_fixed * const normal, const jo_fixed distance)
{
    jo_3d_reflect(__jo_3d_slave.matrix, normal, distance);
}

void                                        jo_3d_slave_place_matrix(const jo_pos3D_fixed * const position, const jo_pos3D_fixed * const x_axis,
                                                                     const jo_pos3D_fixed * const y_axis, const jo_pos3D_fixed * const z_axis)
{
    jo_3d_place(__jo_3d_slave.matrix, position, x_axis, y_axis, z_axis);
}

void                                        jo_3d_slave_set_mirror(const bool mirror)
{
    __jo_3d_slave.mirror = mirror;
    if (mirror)
        __jo_pc_mirror();
}

void                                        jo_3d_slave_set_depth_bias(const int bias)
{
    __jo_3d_slave_depth_bias = bias;
}

/** @brief The depth bias before jo_3d_slave_floor_reflection_begin() */
static int                                  __jo_3d_slave_reflection_bias;

void                                        jo_3d_slave_floor_reflection_begin(const jo_fixed floor_y, const int depth_bias)
{
    jo_pos3D_fixed                          up;

    up.x = 0;
    up.y = -JO_FIXED_1;
    up.z = 0;
    __jo_3d_slave_reflection_bias = __jo_3d_slave_depth_bias;
    jo_3d_slave_push_matrix();
    jo_3d_slave_reflect_matrix(&up, -floor_y);
    jo_3d_slave_set_mirror(true);
    jo_3d_slave_set_depth_bias(depth_bias);
}

void                                        jo_3d_slave_floor_reflection_end(void)
{
    jo_3d_slave_set_depth_bias(__jo_3d_slave_reflection_bias);
    jo_3d_slave_set_mirror(false);
    jo_3d_slave_pop_matrix();
}

void                                        jo_3d_slave_set_fade_distances(const jo_fixed start, const jo_fixed end)
{
    jo_3d_fade_set(&__jo_3d_slave_fade, start, end);
}

void                                        jo_3d_slave_set_guard_band(const int pixels)
{
    __jo_3d_slave_guard_band = pixels < 0 ? 0 : (pixels > JO_3D_MAX_GUARD_BAND ? JO_3D_MAX_GUARD_BAND : pixels);
}

void                                        jo_3d_slave_transform_point(const jo_pos3D_fixed * const in, jo_pos3D_fixed *out)
{
    jo_fixed                                columns[3][3];

    jo_3d_get_columns(__jo_3d_slave.matrix, columns);
    jo_3d_transform_vector(columns, (const jo_fixed *)in, (jo_fixed *)out);
    out->x += __jo_3d_slave.matrix[3][0];
    out->y += __jo_3d_slave.matrix[3][1];
    out->z += __jo_3d_slave.matrix[3][2];
}

bool                                        jo_3d_slave_push_matrix(void)
{
    if (__jo_3d_slave_matrix_level + 1 >= JO_3D_SLAVE_MATRIX_STACK_DEPTH)
        return (false);
    ++__jo_3d_slave_matrix_level;
    jo_3d_copy_matrix(__jo_3d_slave_matrix[__jo_3d_slave_matrix_level], (const jo_fixed (*)[3])__jo_3d_slave_matrix[__jo_3d_slave_matrix_level - 1]);
    __jo_3d_slave.matrix = __jo_3d_slave_matrix[__jo_3d_slave_matrix_level];
    return (true);
}

void                                        jo_3d_slave_pop_matrix(void)
{
    if (__jo_3d_slave_matrix_level <= 0)
        return;
    --__jo_3d_slave_matrix_level;
    __jo_3d_slave.matrix = __jo_3d_slave_matrix[__jo_3d_slave_matrix_level];
}

void                                        jo_3d_slave_translate_matrix_fixed(const jo_fixed x, const jo_fixed y, const jo_fixed z)
{
    jo_3d_matrix_translate(__jo_3d_slave.matrix, x, y, z);
}

void                                        jo_3d_slave_rotate(const int axis, const jo_angle angle)
{
    jo_3d_matrix_rotate(__jo_3d_slave.matrix, axis, angle);
}

void                                        jo_3d_slave_rotate_matrix_axis(const jo_pos3D_fixed * const axis, const jo_angle angle)
{
    jo_3d_rotate_around(__jo_3d_slave.matrix, axis, angle);
}

void                                        jo_3d_slave_rotate_matrix(const int x, const int y, const int z)
{
    if (x)
        jo_3d_matrix_rotate(__jo_3d_slave.matrix, JO_3D_AXIS_X, jo_DEGtoANG_int(x));
    if (y)
        jo_3d_matrix_rotate(__jo_3d_slave.matrix, JO_3D_AXIS_Y, jo_DEGtoANG_int(y));
    if (z)
        jo_3d_matrix_rotate(__jo_3d_slave.matrix, JO_3D_AXIS_Z, jo_DEGtoANG_int(z));
}

void                                        jo_3d_slave_set_scale_fixed(const jo_fixed x, const jo_fixed y, const jo_fixed z)
{
    jo_3d_matrix_scale(__jo_3d_slave.matrix, x, y, z);
}

bool                                        jo_3d_slave_mesh_draw_ranges(const jo_3d_mesh * const mesh, const unsigned int point_count,
                                                                         const jo_3d_polygon_range * const ranges, const int range_count)
{
    return (__jo_3d_slave_draw_ranges_from(mesh, 0, point_count, ranges, range_count));
}

bool                                        __jo_3d_slave_draw_ranges_from(const jo_3d_mesh * const mesh, const unsigned int first_point,
                                                                           const unsigned int point_count,
                                                                           const jo_3d_polygon_range * const ranges, const int range_count)
{
    unsigned int                            used;
    bool                                    result;

    __jo_3d_slave.previous_attribute = JO_NULL;
    used = __jo_3d_slave_command_count;
    result = jo_3d_draw_polygons(&__jo_3d_slave, &mesh->data, first_point, point_count, ranges, range_count, __jo_3d_slave_window,
                                 __jo_3d_slave_commands, __jo_3d_slave_keys, JO_3D_SLAVE_MAX_COMMANDS, &used);
    if (used == __jo_3d_slave_command_count)
        jo_3d_not_drawn(&__jo_3d_slave, &mesh->data);
    __jo_3d_slave_command_count = used;
    return (result);
}

void                                        __jo_3d_cut_mesh_begin(const jo_3d_mesh * const mesh)
{
    JO_SHARED(__jo_3d_cut.first) = 0;
    JO_SHARED(__jo_3d_cut.last) = mesh->data.polygon_count;
    JO_SHARED(__jo_3d_cut.taken[0]) = 0;
    JO_SHARED(__jo_3d_cut.taken[1]) = 0;
    JO_SHARED(__jo_3d_cut.wants[0]) = 0;
    JO_SHARED(__jo_3d_cut.wants[1]) = 0;
}

bool                                        __jo_3d_cut_mesh_draw(const jo_3d_mesh * const mesh)
{
    bool                                    result;

    if (JO_SHARED(__jo_3d_cut.first) >= JO_SHARED(__jo_3d_cut.last))
        return (true);
    __jo_3d_master.cut = true;
    result = __jo_3d_draw_ranges_from(&mesh->data, 0, mesh->data.point_count, JO_NULL, 0);
    __jo_3d_master.cut = false;
    return (result);
}

bool                                        __jo_3d_slave_cut_mesh_draw(const jo_3d_mesh * const mesh)
{
    bool                                    result;

    if (JO_SHARED(__jo_3d_cut.first) >= JO_SHARED(__jo_3d_cut.last))
        return (true);
    __jo_3d_slave.cut = true;
    result = __jo_3d_slave_draw_ranges_from(mesh, 0, mesh->data.point_count, JO_NULL, 0);
    __jo_3d_slave.cut = false;
    return (result);
}

unsigned int                                __jo_3d_cut_mesh_taken(const bool slave)
{
    return (JO_SHARED(__jo_3d_cut.taken[slave ? 1 : 0]));
}

void                                        __jo_3d_save_matrix(jo_3d_saved_matrix * const saved)
{
    jo_memcpy(saved->matrix, JO_3D_CURRENT_MATRIX, sizeof(saved->matrix));
    saved->rotation = JO_3D_CURRENT_ROTATION;
}

void                                        __jo_3d_push_saved_matrix(const jo_3d_saved_matrix * const saved)
{
    jo_3d_push_matrix();
    jo_memcpy(JO_3D_CURRENT_MATRIX, saved->matrix, sizeof(saved->matrix));
    JO_3D_CURRENT_ROTATION = saved->rotation;
}

bool                                        jo_3d_slave_draw_standing_sprite(const int sprite_id, const jo_pos3D_fixed * const foot,
                                                                             const jo_fixed width, const jo_fixed height,
                                                                             const jo_fixed sway, const bool flip)
{
    jo_pos3D_fixed                          v;
    jo_pos2D_fixed                          points[4];
    jo_vdp1_sprite_attribute                attr;
    jo_fixed                                k;
    int                                     w;
    int                                     h;
    int                                     key;

    if (sprite_id < 0 || sprite_id >= JO_MAX_SPRITE || __jo_3d_slave_command_count >= JO_3D_SLAVE_MAX_COMMANDS)
        return (false);
#ifdef JO_DEBUG
    if (__JO_SPRITE_IS_MISSING(sprite_id))
        return (false);
#endif
    if (!jo_3d_standing_sprite_foot(__jo_3d_slave.matrix, foot, &v, &k, __jo_3d_slave_projection_distance) ||
        !jo_3d_standing_sprite_points(&v, k, width, height, sway, flip, points, &w, &h))
        return (false);
    // Far away: a smaller copy of the texture. The command of jo_3d_draw_standing_sprite() (the sprite attributes of the
    // master CPU at jo_3d_slave_begin()), with the window and the depth bias of the slave CPU
    __jo_sprite_attributes_of(&attr, jo_3d_mipmap(sprite_id, w, h), &__jo_3d_slave_sprite_attributes);
    jo_3d_fade_attribute(&attr, &__jo_3d_slave_fade, sprite_id, v.z);
    if (!__jo_vdp1_write_sprite_4p(&__jo_3d_slave_commands[__jo_3d_slave_command_count], points, v.z, &attr, __jo_3d_slave_window,
                                   __jo_3d_slave_near_z))
        return (false);
    key = JO_FIXED_TO_INT(v.z) + __jo_3d_slave_depth_bias;
    __jo_3d_slave_keys[__jo_3d_slave_command_count++] = key < 0 ? 0 : (key > JO_VDP1_MAX_KEY ? JO_VDP1_MAX_KEY : (unsigned short)key);
    return (true);
}

bool                                        jo_3d_slave_mesh_draw_points_ranges(const jo_3d_mesh * const mesh, const jo_3d_polygon_range * const points,
                                                                                const int point_range_count,
                                                                                const jo_3d_polygon_range * const ranges, const int range_count)
{
    bool                                    result;

    __jo_3d_slave.point_ranges = points;
    __jo_3d_slave.point_range_count = point_range_count;
    result = jo_3d_slave_mesh_draw_ranges(mesh, mesh->data.point_count, ranges, range_count);
    __jo_3d_slave.point_ranges = JO_NULL;
    __jo_3d_slave.point_range_count = 0;
    return (result);
}

bool                                        __jo_3d_slave_draw_parts(const jo_3d_polygon_data * const pdata, const jo_3d_part * const parts,
                                                                     const int part_count)
{
    unsigned int                            used;
    bool                                    result;

    __jo_3d_slave.parts = parts;
    __jo_3d_slave.part_count = part_count;
    __jo_3d_slave.previous_attribute = JO_NULL;
    used = __jo_3d_slave_command_count;
    result = jo_3d_draw_polygons(&__jo_3d_slave, pdata, 0, pdata->point_count, JO_NULL, 0, __jo_3d_slave_window,
                                 __jo_3d_slave_commands, __jo_3d_slave_keys, JO_3D_SLAVE_MAX_COMMANDS, &used);
    if (used == __jo_3d_slave_command_count)
        jo_3d_not_drawn(&__jo_3d_slave, pdata);
    __jo_3d_slave_command_count = used;
    __jo_3d_slave.parts = JO_NULL;
    __jo_3d_slave.part_count = 0;
    return (result);
}

int                                         jo_3d_slave_get_current_command_count(void)
{
    // (also read by the master CPU while the slave CPU draws: without the cache)
#ifdef JO_PC
    return (__jo_pc_commands((int)__jo_3d_slave_command_count));
#else
    return ((int)*(volatile unsigned int *)JO_CACHE_THROUGH(&__jo_3d_slave_command_count));
#endif
}

/** @brief The commands of the slave CPU to copy in the frame (see jo_3d_slave_end()) */
typedef struct
{
    jo_vdp1_command                         *commands;
    unsigned short                          *keys;
    unsigned short                          *windows;
    unsigned int                            count;
    unsigned short                          window;
}                                           jo_3d_slave_copy;

/** @brief The copies waiting (as many as the jobs of the slave CPU: an entry is used again after its job is done) */
static jo_3d_slave_copy                     __jo_3d_slave_copies[8];
static unsigned int                         __jo_3d_slave_copy_index = 0;

/** @brief Copy the commands of the slave CPU in the frame (a job of the slave CPU: the master CPU doesn't wait for the copy, the
 *  jobs are done in order: before the frame is sent, and before the slave CPU draws again in its command table)
 *  @param argument Copy (jo_3d_slave_copy)
 */
static void                                 jo_3d_slave_copy_job(void *argument)
{
    const jo_3d_slave_copy                  *c;
    register unsigned int                   i;

    c = (const jo_3d_slave_copy *)argument;
    // The commands are copied by the DMA controller of the slave CPU while the slave CPU sorts the frame (its next
    // job, which needs the keys only): jo_memcpy() took 1 ms of the slave CPU for 400 commands. jo_vdp1_send_frame()
    // waits for the end of the copy before the SCU DMA reads the commands. The slave CPU draws again in its table
    // only after the frame is sent: the source is not changed before the end of the copy.
    jo_dma_copy_async(__jo_3d_slave_commands, c->commands, c->count * sizeof(jo_vdp1_command));
    jo_memcpy(c->keys, __jo_3d_slave_keys, c->count * sizeof(unsigned short));
    for (JO_ZERO(i); i < c->count; ++i)
        c->windows[i] = c->window;
}

/** @brief VDP1 commands kept for what is drawn after jo_3d_slave_end() (see jo_3d_slave_set_kept_commands()) */
static int                                  __jo_3d_slave_kept_commands = 0;

void                                        jo_3d_slave_set_kept_commands(const int count)
{
    __jo_3d_slave_kept_commands = JO_MAX(count, 0);
}

void                                        jo_3d_slave_end(void)
{
    int                                     room;
    jo_vdp1_command                         *commands;
    unsigned short                          *keys;
    unsigned int                            reserved;
    jo_3d_slave_copy                        *c;

#ifdef JO_DEBUG
    __jo_3d_slave_open = false;
#endif
    // (the counts of the slave CPU even without command: all its polygons hidden)
    __jo_3d_polygon_count += __jo_3d_slave_polygon_count;
    __jo_3d_vertice_count += __jo_3d_slave_vertice_count;
    __jo_3d_displayed_polygon_count += __jo_3d_slave_displayed_polygon_count;
    __jo_3d_slave_last_command_count = __jo_3d_slave_command_count;
    // (added once: a second jo_3d_slave_end() adds nothing)
    JO_ZERO(__jo_3d_slave_polygon_count);
    JO_ZERO(__jo_3d_slave_vertice_count);
    JO_ZERO(__jo_3d_slave_displayed_polygon_count);
    if (__jo_3d_slave_command_count == 0)
        return;
    // (not the commands kept for what is drawn after, see jo_3d_slave_set_kept_commands())
    room = jo_vdp1_command_max() - __jo_vdp1_frame_command_count() - __jo_3d_slave_kept_commands;
    commands = __jo_vdp1_reserve_commands((unsigned int)JO_MAX(0, JO_MIN((int)__jo_3d_slave_command_count, room)), &keys, &reserved);
    // The slave CPU copies its commands (with the window of the slave CPU): about 1 ms of the master CPU for 500 commands
    c = &__jo_3d_slave_copies[__jo_3d_slave_copy_index];
    __jo_3d_slave_copy_index = (__jo_3d_slave_copy_index + 1) & 7;
    c->commands = commands;
    c->keys = keys;
    c->count = reserved;
    c->window = (unsigned short)__jo_3d_slave_window;
    c->windows = __jo_vdp1_commit_commands_without_window(reserved);
    if (reserved > 0)
    {
        __jo_core_add_slave_job(jo_3d_slave_copy_job, c);
        __jo_3d_slave_copy_started = true;
    }
    JO_ZERO(__jo_3d_slave_command_count);
}

int                                         jo_3d_slave_get_command_count(void)
{
    return (__jo_pc_commands((int)__jo_3d_slave_last_command_count));
}

/*
** The meshes shared by the 2 CPUs (see jo_3d_shared_begin()): the master CPU gives a mesh to the slave CPU when the slave
** CPU has less work waiting than this mesh, and draws the others itself at once. No CPU waits for the other one while
** there are meshes to draw: the slave CPU starts with the first mesh, while the master CPU still computes the matrices of
** the next ones
*/

/** @brief Meshes waiting for the slave CPU at most (a ring: the place of a mesh is free again when it is drawn) */
# ifndef JO_3D_SHARED_MAX
#  define JO_3D_SHARED_MAX                  (128)
# endif
_Static_assert((JO_3D_SHARED_MAX & (JO_3D_SHARED_MAX - 1)) == 0, "JO_3D_SHARED_MAX: a power of 2");
/** @brief The count of the other CPU ends: no more mesh given (the master CPU), no more room in the command table (the slave
 *  CPU). One word read through the cache gives the count and its end */
# define JO_3D_SHARED_END                   (0x80000000)
/** @brief The lines of the cache of a mesh given (the slave CPU purges them before it reads the mesh: it kept the mesh that
 *  was at this place of the ring) */
# define JO_3D_SHARED_CACHE_LINES           (4)
/** @brief Meshes that the master CPU draws in one go, taken back from the last ones given (see jo_3d_shared_take_back()).
 *  Measured with cubes on both CPUs: 3 % more of them from 16 to 32 than with 6 (the code of the drawing stays longer in the
 *  cache of the master CPU), a quarter less with 48 (over the meshes that can wait, JO_3D_SHARED_BACKLOG_MAX). A quarter
 *  of a smaller ring: with a burst over the meshes that can wait, the master CPU would never take one back and would wait
 *  for the slave CPU with the ring full */
# define JO_3D_SHARED_BURST_MOST            (24)
# define JO_3D_SHARED_BURST                 (JO_MIN(JO_3D_SHARED_BURST_MOST, JO_DIV_BY_4(JO_3D_SHARED_MAX)))
/** @brief Meshes left to the slave CPU before the first one taken back: the one it draws and the next one */
# define JO_3D_SHARED_MARGIN                (2)
/** @brief Meshes that wait for the slave CPU when the master CPU takes some back: the least, and the most (found while the
 *  game runs: enough for the slave CPU to draw as long as the master CPU does, see jo_3d_shared_take_back()) */
# define JO_3D_SHARED_BACKLOG_MIN           (JO_3D_SHARED_BURST + JO_3D_SHARED_MARGIN)
# define JO_3D_SHARED_BACKLOG_MAX           (JO_DIV_BY_2(JO_3D_SHARED_MAX))
_Static_assert(JO_3D_SHARED_BACKLOG_MIN <= JO_3D_SHARED_BACKLOG_MAX, "JO_3D_SHARED_MAX: 8 meshes at least");
/** @brief Points that the master CPU takes back in one go at most: a burst of small meshes (cubes). The points do not tell the time of a mesh (a
 *  car that reflects its surroundings takes several times the one of a road): with half of all the points in one go, one CPU had
 *  the cars of a race and the other one waited for half of the frame */
# define JO_3D_SHARED_BURST_POINTS          (JO_3D_SHARED_BURST_MOST * 8)

/** @brief A mesh given to the slave CPU: drawn with the matrix and the depth bias of its call */
typedef struct
{
    jo_3d_matrix                            matrix;
    jo_3d_mesh                              *mesh;
    int                                     depth_bias;
    unsigned int                            points_before;  // Points of all the meshes given before this one
    unsigned int                            rotation;       // Its matrix is known as a rotation (see __jo_3d_matrix_rotation)
}                                           jo_3d_shared_mesh;
# ifndef JO_PC
_Static_assert(sizeof(jo_3d_shared_mesh) == JO_SH2_CACHE_LINE_SIZE * JO_3D_SHARED_CACHE_LINES, "jo_3d_shared_mesh: whole lines of the cache");
# endif

static jo_3d_shared_mesh                    __jo_3d_shared_meshes[JO_3D_SHARED_MAX] __attribute__((aligned(JO_SH2_CACHE_LINE_SIZE)));
/** @brief Meshes given by the master CPU (JO_3D_SHARED_END: no more), meshes taken by the slave CPU (JO_3D_SHARED_END: its
 *  command table is full); each one read by the other CPU through its cache */
static unsigned int                         __jo_3d_shared_given JO_3D_HOT_DATA(02) = 0;
static unsigned int                         __jo_3d_shared_taken = 0;
/** @brief Points of the meshes given */
static unsigned int                         __jo_3d_shared_points JO_3D_HOT_DATA(02) = 0;
static bool                                 __jo_3d_shared_open JO_3D_HOT_DATA(02) = false;
static bool                                 __jo_3d_shared_started = false;
/** @brief The master CPU prepared its meshes (at the first one: with the window and the settings of that call) */
static bool                                 __jo_3d_shared_prepared JO_3D_HOT_DATA(02) = false;
/** @brief The last mesh went to the slave CPU: a mesh sorted with the one before it (JO_3D_SORT_PREVIOUS) follows it there */
static bool                                 __jo_3d_shared_last_given JO_3D_HOT_DATA(02) = false;

/** @brief What a CPU prepared once for all the meshes of jo_3d_shared_begin(): the parameters of the transformation and of
 *  the polygon loop that come from its window and from its settings. A mesh then costs only what depends on it
 *  (jo_3d_batch_mesh()): the general entry (jo_3d_draw_polygons()) prepares them for each object, more time than the
 *  points and the polygons of a small one */
typedef struct                              jo_3d_batch_data
{
    jo_3d_transform_params                  transform;
    jo_3d_polygon_loop                      loop;
    jo_3d_draw_state                        state;
    jo_3d_light_context                     light;
    jo_3d_clip_context                      clip;
    int                                     window;
    bool                                    ready;      // false: the meshes of this CPU go through the general entry
}                                           jo_3d_batch;

/** @brief The master CPU, the slave CPU */
static jo_3d_batch                          __jo_3d_batches[2] JO_3D_HOT_DATA(00);

/** @brief Check if a CPU draws the next object with something of its own, set around the call that draws it or by another
 *  file: ranges of points, the parts of a skeleton, a front layer, a forced sort key, the tiles of a subdivided polygon,
 *  gouraud tables of the frame, the pixel count of the profiler; or the fog or the light at the vertices is compiled (their
 *  commands are finished after the loop)
 */
static  __jo_force_inline bool              jo_3d_draws_its_own_way(const jo_3d_cpu_context * const ctx)
{
#ifdef JO_3D_FINISH_COMMANDS
    JO_UNUSED_ARG(ctx);
    return (true);
#else
    if (ctx->point_ranges != JO_NULL || ctx->parts != JO_NULL || ctx->front_shift >= 0 || ctx->forced_key >= 0 || ctx->texture_words != 0 ||
        __jo_3d_gouraud_frame_offset != JO_NULL)
        return (true);
# ifdef JO_COMPILE_WITH_PROFILER_SUPPORT
    if (__jo_profile_pixels)
        return (true);
# endif
    return (false);
#endif
}

/** @brief Check if a setting makes a CPU draw its objects through the general entry: a tint, an environment map, vertex
 *  indexes apart, the DSP
 *  @remarks Each function that writes one of them sets __jo_vdp1_view_changed (the view kept by jo_3d_mesh_draw() reads them
 *  only then, see jo_3d_kept_view_get())
 */
static  __jo_force_inline bool              jo_3d_is_set_its_own_way(const jo_3d_cpu_context * const ctx)
{
    return (__jo_3d_environment_count != 0 || __jo_3d_index_count != 0 || (ctx->slave ? __jo_3d_slave_tint : __jo_3d_tint) != 0 ||
            __jo_3d_dsp_cpu == (ctx->slave ? 1 : 0));
}

/** @brief Check if a CPU draws with nothing that the general entry sets for each object (see jo_3d_draws_its_own_way() and
 *  jo_3d_is_set_its_own_way()) */
static  __jo_force_inline bool              jo_3d_batch_possible(const jo_3d_cpu_context * const ctx)
{
    return (!jo_3d_draws_its_own_way(ctx) && !jo_3d_is_set_its_own_way(ctx));
}

/** @brief Prepare the meshes of jo_3d_shared_begin() for a CPU (on this CPU)
 *  @remarks Not ready when the CPU draws with something that the general entry sets for each object (see
 *  jo_3d_batch_possible())
 */
static void                                 jo_3d_batch_begin(jo_3d_cpu_context * const ctx, jo_3d_batch * const batch, const int window)
{
#ifdef JO_3D_FINISH_COMMANDS
    JO_UNUSED_ARG(ctx);
    JO_UNUSED_ARG(window);
    batch->ready = false;
#else
    jo_vdp1_window                          *w;
    jo_fixed                                near_z;
    int                                     right;
    int                                     bottom;

    batch->ready = false;
    if (!jo_3d_batch_possible(ctx))
        return;
    w = &__jo_vdp1_windows[window];
    ctx->clip_mode = w->clip_mode;
    near_z = *ctx->near_z;
    jo_3d_window_size(w, window, &right, &bottom);
    jo_3d_set_transform_view(ctx, &batch->transform, near_z, JO_3D_WINDOW_CX(w), JO_3D_WINDOW_CY(w), right, bottom);
    jo_3d_set_loop_view(ctx, w, near_z, right, bottom, &batch->state, &batch->loop, &batch->light, &batch->clip);
    batch->window = window;
    batch->ready = true;
#endif
}

/** @brief Draw a mesh with what jo_3d_batch_begin() prepared: its points, then its polygons by the assembly loop (the same
 *  loops as jo_3d_draw_polygons())
 *  @return false if the command table is full
 */
JO_3D_HOT_CODE(07) static __attribute__((noinline)) bool       jo_3d_batch_mesh(jo_3d_cpu_context * const ctx, jo_3d_batch * const batch,
                                                             const jo_3d_polygon_data * const pdata, jo_vdp1_command * const commands,
                                                             unsigned short * const keys, const unsigned int reserved,
                                                             unsigned int * const used)
{
    const unsigned int                      count = pdata->point_count;
    bool                                    result;

    *ctx->vertice_count += count;
    *ctx->polygon_count += pdata->polygon_count;
    ctx->points = pdata->points;
    ctx->point_count = count;
    jo_profile_begin(JO_PROFILE_3D_VERTICES);
    if (count != 0)
        jo_3d_transform_with(ctx, pdata->points, count, &batch->transform);
    jo_profile_end(JO_PROFILE_3D_VERTICES);
    jo_profile_count(JO_PROFILE_3D_VERTEX_COUNT, count);
    jo_profile_count(JO_PROFILE_3D_POLYGON_COUNT, pdata->polygon_count);
    jo_3d_set_loop_mesh(ctx, pdata, count, commands, keys, reserved, used, 0, &batch->state, &batch->loop, &batch->light, &batch->clip);
    if (pdata->polygon_count >= JO_3D_MESH_REJECTION_POLYGONS && count != 0 && jo_3d_all_points_outside(ctx, count))
        return (true);
    jo_profile_begin(JO_PROFILE_3D_POLYGONS);
    result = __jo_3d_polygon_loop(&batch->loop, jo_3d_set_loop_range(&batch->loop, pdata, JO_NULL, 0, pdata->polygon_count), pdata->attributes);
    jo_profile_end(JO_PROFILE_3D_POLYGONS);
    return (result);
}

/** @brief A window read word by word (see jo_3d_kept_view) */
typedef int __attribute__((may_alias))      jo_3d_window_word;
# define JO_3D_WINDOW_WORDS                 (sizeof(jo_vdp1_window) / sizeof(jo_3d_window_word))
_Static_assert(sizeof(jo_vdp1_window) % sizeof(jo_3d_window_word) == 0, "jo_3d_kept_view: the window is compared word by word");

/** @brief What the master CPU prepared for the meshes drawn one by one (jo_3d_mesh_draw()), kept from a mesh to the next
 *  one while the window, the projection and the settings it was prepared with are the same: the mesh is then drawn as a
 *  mesh of jo_3d_shared_begin() by the master CPU (jo_3d_batch_mesh()). Prepared for each mesh by the general entry
 *  (jo_3d_draw_polygons()), the master CPU ran 149 lines of code and read 80 lines of data for a cube, in a cache of 256
 *  lines: it reloaded 118 lines for each cube.
 *  The window, the system clipping area, the size of the screen and the settings that send the objects through the general
 *  entry (jo_3d_is_set_its_own_way()) are read when one of them was written (__jo_vdp1_view_changed) and at the first object
 *  of each frame; the other settings, for each object */
typedef struct
{
    jo_3d_batch                             batch;
    jo_3d_window_word                       window[JO_3D_WINDOW_WORDS];     // (a copy of the window it was prepared with)
    bool                                    blocked;    // A setting sends the objects through the general entry (until one changes)
}                                           jo_3d_kept_view;

static jo_3d_kept_view                      __jo_3d_kept_view JO_3D_HOT_DATA(06);

/** @brief Check if the view kept by the master CPU was prepared with the settings of now: all that
 *  jo_3d_set_transform_view() and jo_3d_set_loop_view() read, apart from the window (see jo_3d_kept_view_window_is_same())
 *  @param window The current window
 */
static  __jo_force_inline bool              jo_3d_kept_view_settings_are_same(const jo_3d_kept_view * const kept, const int window)
{
    const jo_3d_batch * const               batch = &kept->batch;

    return (batch->ready && batch->window == window && batch->state.near_z == *__jo_3d_master.near_z &&
            batch->transform.pd == *__jo_3d_master.projection_distance && batch->transform.guard == *__jo_3d_master.guard_band &&
            batch->loop.mirror == (__jo_3d_master.mirror ? JO_3D_LOOP_MIRRORED : 0) &&
            batch->loop.palette_light_levels == __jo_3d_palette_light_levels && batch->loop.palette_light_stride == __jo_3d_palette_light_stride);
}

/** @brief Check if the view kept by the master CPU was prepared with the window of now: its rectangle, its area (the system
 *  clipping, the off-screen window) and the resolution of the screen
 *  @param w The window (window: its index)
 */
static  __jo_force_inline bool              jo_3d_kept_view_window_is_same(const jo_3d_kept_view * const kept, const jo_vdp1_window * const w,
                                                                           const int window)
{
    const jo_3d_batch * const               batch = &kept->batch;
    const jo_3d_window_word * const         words = (const jo_3d_window_word *)w;
    jo_3d_window_word                       changed;
    unsigned int                            i;

    for (JO_ZERO(i), JO_ZERO(changed); i < JO_3D_WINDOW_WORDS; ++i)
        changed |= words[i] ^ kept->window[i];
    if (changed != 0 || batch->loop.hires != (__jo_screen.hires ? 1U : 0U))
        return (false);
    return (w->screen || (batch->transform.right == __jo_vdp1_window_area_right(window) &&
                          batch->transform.bottom == __jo_vdp1_window_area_bottom(window)));
}

/** @brief Prepare the view kept by the master CPU if it is not the one of now (apart from the code run for each object)
 *  @return false if the master CPU draws with something that the general entry sets for each object
 */
static __attribute__((noinline)) bool       jo_3d_kept_view_prepare(jo_3d_kept_view * const kept, const int window)
{
    const jo_3d_window_word * const         words = (const jo_3d_window_word *)&__jo_vdp1_windows[window];
    unsigned int                            i;

    __jo_vdp1_view_changed = false;
    kept->blocked = jo_3d_is_set_its_own_way(&__jo_3d_master);
    if (kept->blocked)
        return (false);
    if (jo_3d_kept_view_settings_are_same(kept, window) && jo_3d_kept_view_window_is_same(kept, &__jo_vdp1_windows[window], window))
        return (true);
    jo_3d_batch_begin(&__jo_3d_master, &kept->batch, window);
    for (JO_ZERO(i); i < JO_3D_WINDOW_WORDS; ++i)
        kept->window[i] = words[i];
    return (kept->batch.ready);
}

#ifdef JO_DEBUG
/** @brief JO_DEBUG: the view kept is checked for one object out of this number (for each object, the frame of 40 cubes took
 *  9 % more time: a view out of date stays so for the objects that follow, the check finds it a few objects later) */
# define JO_3D_KEPT_VIEW_CHECKED_EVERY      (8)
static unsigned int                         __jo_3d_kept_view_draws = 0;

/** @brief JO_DEBUG: check that the view kept by the master CPU is the one it would prepare now (a setting that
 *  jo_3d_kept_view_get() doesn't compare; apart from the code run for each object) */
static __attribute__((noinline)) void       jo_3d_kept_view_check(const jo_3d_kept_view * const kept, const int window)
{
    static jo_3d_batch                      now;
    const jo_3d_batch * const               batch = &kept->batch;

    jo_3d_batch_begin(&__jo_3d_master, &now, window);
    if (!now.ready || now.transform.near_z != batch->transform.near_z || now.transform.pd != batch->transform.pd ||
        now.transform.cx != batch->transform.cx || now.transform.cy != batch->transform.cy || now.transform.right != batch->transform.right ||
        now.transform.bottom != batch->transform.bottom || now.transform.guard != batch->transform.guard ||
        now.transform.view_delta != batch->transform.view_delta || now.state.ctx != batch->state.ctx || now.state.w != batch->state.w ||
        now.state.right != batch->state.right || now.state.bottom != batch->state.bottom || now.light.direction != batch->light.direction ||
        now.loop.vertices != batch->loop.vertices || now.loop.zlimit != batch->loop.zlimit || now.loop.clip_mode != batch->loop.clip_mode ||
        now.loop.displayed != batch->loop.displayed || now.loop.previous_z != batch->loop.previous_z ||
        now.loop.palette_light_levels != batch->loop.palette_light_levels || now.loop.palette_light_stride != batch->loop.palette_light_stride ||
        now.loop.light_clamp != batch->loop.light_clamp || now.loop.hires != batch->loop.hires || now.loop.mirror != batch->loop.mirror ||
# ifdef JO_COMPILE_WITH_3D_CEL_SHADING_SUPPORT
        now.loop.light_bands != batch->loop.light_bands ||
# endif
        now.loop.window_left != batch->loop.window_left || now.loop.window_right != batch->loop.window_right ||
        now.loop.window_top != batch->loop.window_top || now.loop.window_bottom != batch->loop.window_bottom ||
        now.loop.pre_clipping != batch->loop.pre_clipping)
        jo_core_error("3D: the view kept by jo_3d_mesh_draw() is out of date");
}
#endif

/** @brief The view kept by the master CPU for an object drawn alone (see jo_3d_kept_view), prepared again when something it
 *  depends on changed
 *  @param point_count Number of points of the object
 *  @return What jo_3d_batch_mesh() draws with, JO_NULL if the object must go through the general entry
 */
JO_3D_HOT_CODE(00) static __attribute__((noinline)) jo_3d_batch *jo_3d_kept_view_get(const unsigned int point_count)
{
    jo_3d_kept_view * const                 kept = &__jo_3d_kept_view;
    const int                               window = __jo_vdp1_current_window;

    if (point_count > __jo_3d_master.max_vertices || jo_3d_draws_its_own_way(&__jo_3d_master))
        return (JO_NULL);
    if (!__jo_vdp1_view_changed && kept->blocked)
        return (JO_NULL);
    if ((__jo_vdp1_view_changed || !jo_3d_kept_view_settings_are_same(kept, window)) && !jo_3d_kept_view_prepare(kept, window))
        return (JO_NULL);
#ifdef JO_DEBUG
    if (++__jo_3d_kept_view_draws % JO_3D_KEPT_VIEW_CHECKED_EVERY == 0)
        jo_3d_kept_view_check(kept, window);
#endif
    __jo_3d_master.clip_mode = (unsigned short)kept->batch.loop.clip_mode;
    return (&kept->batch);
}

/** @brief Check if a mesh can be drawn by jo_3d_batch_mesh() (JO_DEBUG: what the CPU prepared is still what it draws with) */
static  __jo_force_inline bool              jo_3d_batch_draws(const jo_3d_cpu_context * const ctx, const jo_3d_batch * const batch,
                                                              const jo_3d_polygon_data * const pdata, const int window)
{
    if (!batch->ready || pdata->point_count > ctx->max_vertices)
        return (false);
#ifdef JO_DEBUG
    if (batch->window != window || batch->state.near_z != *ctx->near_z || batch->transform.pd != *ctx->projection_distance ||
        batch->transform.guard != *ctx->guard_band || (ctx->slave ? __jo_3d_slave_tint : __jo_3d_tint) != 0 ||
        __jo_3d_environment_count != 0 || __jo_3d_index_count != 0)
    {
        jo_core_error("Window, projection, tint or environment changed before jo_3d_shared_end()");
        return (false);
    }
#else
    JO_UNUSED_ARG(window);
#endif
    return (true);
}

/** @brief A mesh of jo_3d_shared_begin() drawn by the master CPU with what it prepared, and a matrix (the current one, or the
 *  one of a mesh given: read where it is)
 *  @return false if the mesh can't be drawn this way (see jo_3d_batch_draws(), a polygon filter): nothing done
 */
JO_3D_HOT_CODE(11) static __attribute__((noinline)) bool       jo_3d_shared_draw_with(jo_3d_mesh * const mesh, jo_fixed (* const matrix)[3], const bool rotation)
{
    jo_vdp1_command                         *commands;
    unsigned short                          *keys;
    unsigned int                            reserved;
    unsigned int                            used;
    bool                                    result;

    if (__jo_3d_master_polygon_filter != JO_NULL || !jo_3d_batch_draws(&__jo_3d_master, &__jo_3d_batches[0], &mesh->data, __jo_vdp1_current_window))
        return (false);
#ifdef JO_COMPILE_WITH_3D_CEL_SHADING_SUPPORT
    __jo_3d_outline_last_drawn = &mesh->data;
#endif
    __jo_3d_master.matrix = matrix;
    __jo_3d_master.previous_attribute = JO_NULL;
    commands = __jo_vdp1_reserve_commands(JO_3D_RESERVE_ALL_COMMANDS, &keys, &reserved);
    JO_ZERO(used);
    __jo_3d_master.rotation = rotation;
    result = jo_3d_batch_mesh(&__jo_3d_master, &__jo_3d_batches[0], &mesh->data, commands, keys, reserved, &used);
    __jo_3d_master.rotation = false;
    if (!result)
        return (true);
    if (used == 0)
        jo_3d_not_drawn(&__jo_3d_master, &mesh->data);
    __jo_vdp1_commit_commands(used);
    return (true);
}

/** @brief A mesh of jo_3d_shared_begin() drawn by the master CPU: as jo_3d_mesh_draw(), with what the master CPU prepared */
static void                                 jo_3d_shared_draw(jo_3d_mesh * const mesh)
{
    if (!jo_3d_shared_draw_with(mesh, JO_3D_CURRENT_MATRIX, JO_3D_CURRENT_ROTATION))
        jo_3d_mesh_draw(mesh);
}

/** @brief A mesh of jo_3d_shared_begin() drawn by the slave CPU: as jo_3d_slave_mesh_draw(), with what the slave CPU prepared */
static bool                                 jo_3d_shared_slave_draw(const jo_3d_mesh * const mesh)
{
    unsigned int                            used;
    bool                                    result;

    if (!jo_3d_batch_draws(&__jo_3d_slave, &__jo_3d_batches[1], &mesh->data, __jo_3d_slave_window))
        return (jo_3d_slave_mesh_draw(mesh));
    __jo_3d_slave.previous_attribute = JO_NULL;
    used = __jo_3d_slave_command_count;
    result = jo_3d_batch_mesh(&__jo_3d_slave, &__jo_3d_batches[1], &mesh->data, __jo_3d_slave_commands, __jo_3d_slave_keys, JO_3D_SLAVE_MAX_COMMANDS,
                              &used);
    if (used == __jo_3d_slave_command_count)
        jo_3d_not_drawn(&__jo_3d_slave, &mesh->data);
    __jo_3d_slave_command_count = used;
    return (result);
}

/** @brief A mesh given to the slave CPU that it could not draw: by the master CPU, its matrix in place of the current one */
static void                                 jo_3d_shared_draw_on_master(const jo_3d_shared_mesh * const item)
{
    int                                     bias;

    jo_3d_push_matrix();
    jo_memcpy(JO_3D_CURRENT_MATRIX, item->matrix, sizeof(jo_3d_matrix));
    JO_3D_CURRENT_ROTATION = item->rotation;
    bias = __jo_vdp1_depth_bias;
    jo_3d_set_depth_bias(item->depth_bias);
    jo_3d_shared_draw(item->mesh);
    jo_3d_set_depth_bias(bias);
    jo_3d_pop_matrix();
}

/** @brief The job of the slave CPU: the meshes given, in their order, until the master CPU closes the list */
JO_3D_HOT_CODE(10) static void                                 jo_3d_shared_slave_job(void)
{
    jo_3d_shared_mesh                       *item;
    jo_fixed                                (*matrix)[3];
    unsigned int                            taken;
    unsigned int                            given;
    unsigned int                            line;

    JO_ZERO(taken);
    jo_3d_batch_begin(&__jo_3d_slave, &__jo_3d_batches[1], __jo_3d_slave_window);
    // (a mesh is drawn with its matrix where the master CPU wrote it: not copied in the matrix of the slave CPU)
    matrix = __jo_3d_slave.matrix;
    for (;;)
    {
        given = JO_SHARED(__jo_3d_shared_given);
        // (not below the count: no mesh left, or the master CPU took back the meshes from the count while this CPU drew one of
        // them, and it gives that one back, see jo_3d_shared_take_back())
        if ((int)((given & ~JO_3D_SHARED_END) - taken) <= 0)
        {
            if (given & JO_3D_SHARED_END)
                break;
            jo_cpu_pause();
            continue;
        }
        item = &__jo_3d_shared_meshes[taken & (JO_3D_SHARED_MAX - 1)];
        for (JO_ZERO(line); line < JO_3D_SHARED_CACHE_LINES; ++line)
            *(volatile unsigned int *)(JO_SH2_CACHE_PURGE_AREA | ((unsigned int)item + line * JO_SH2_CACHE_LINE_SIZE)) = 0;
        __jo_3d_slave.matrix = item->matrix;
        __jo_3d_slave.rotation = item->rotation;
        jo_3d_slave_set_depth_bias(item->depth_bias);
        if (!jo_3d_shared_slave_draw(item->mesh))
        {
            JO_SHARED(__jo_3d_shared_taken) = taken | JO_3D_SHARED_END;
            break;
        }
        JO_SHARED(__jo_3d_shared_taken) = ++taken;
    }
    __jo_3d_slave.matrix = matrix;
    __jo_3d_slave.rotation = false;
}

void                                        jo_3d_shared_begin(void)
{
#ifdef JO_DEBUG
    if (__jo_3d_shared_open)
        jo_core_error("jo_3d_shared_end() missing");
#endif
    __jo_3d_shared_open = true;
    __jo_3d_shared_last_given = false;
    __jo_3d_batches[0].ready = false;
    __jo_3d_shared_prepared = false;
}

/** @brief Points of the meshes given that the slave CPU did not draw yet (the one it draws now included)
 *  @param taken Meshes taken by the slave CPU
 */
static __jo_force_inline unsigned int       jo_3d_shared_waiting_points(const unsigned int taken)
{
    if (taken == __jo_3d_shared_given)
        return (0);
    return (__jo_3d_shared_points - __jo_3d_shared_meshes[taken & (JO_3D_SHARED_MAX - 1)].points_before);
}

/** @brief Meshes that wait for the slave CPU when the master CPU takes some back (kept from a frame to the next one) */
static unsigned int                         __jo_3d_shared_backlog = JO_3D_SHARED_BACKLOG_MIN;

/** @brief Check if a mesh is sorted with the one drawn before it (JO_3D_SORT_PREVIOUS: drawn by the same CPU, after it) */
static __jo_force_inline bool               jo_3d_shared_follows(const jo_3d_mesh * const mesh)
{
    return (mesh->data.polygon_count > 0 && (mesh->data.attributes[0].sort & JO_3D_SORT_MASK) == JO_3D_SORT_PREVIOUS);
}

/** @brief The master CPU draws the last meshes given, that the slave CPU has not reached: about half of the points that
 *  wait, in one go (the code and the data of the drawing stay in the cache of the CPU from a mesh to the next one: a mesh
 *  drawn between 2 matrices reloaded about 30 lines of the cache)
 *  @return true if it drew some
 *  @remarks The slave CPU reads the count of the meshes given before each mesh: JO_3D_SHARED_MARGIN meshes are left
 *           between the one it draws and the first one taken back (it can't reach it before it reads the new count)
 */
JO_3D_HOT_CODE(09) static bool                                 jo_3d_shared_take_back(const bool last)
{
    const jo_3d_shared_mesh                 *item;
    unsigned int                            given;
    unsigned int                            taken;
    unsigned int                            first;
    unsigned int                            wanted;
    int                                     bias;

    given = __jo_3d_shared_given;
    taken = JO_SHARED(__jo_3d_shared_taken);
    if (((given | taken) & JO_3D_SHARED_END) || (int)(given - taken) <= JO_3D_SHARED_MARGIN)
        return (false);
    // (the last meshes: half of the points for each CPU at most. Before: a few meshes, and the slave CPU keeps the other ones)
    wanted = last ? JO_MIN(JO_DIV_BY_2(jo_3d_shared_waiting_points(taken)), JO_3D_SHARED_BURST_POINTS) : JO_3D_SHARED_BURST_POINTS;
    for (first = given; first - taken > JO_3D_SHARED_MARGIN && given - first < JO_3D_SHARED_BURST; --first)
        if (__jo_3d_shared_points - __jo_3d_shared_meshes[first & (JO_3D_SHARED_MAX - 1)].points_before >= wanted && first != given)
            break;
    // (a mesh sorted with the one before it stays with it)
    for (; first != given && jo_3d_shared_follows(__jo_3d_shared_meshes[first & (JO_3D_SHARED_MAX - 1)].mesh); ++first)
        ;
    if (first == given)
        return (false);
    __jo_3d_shared_given = first;
    // (the slave CPU writes the mesh it takes, then reads the count of the meshes given: the mesh it takes now is below the
    // new count, or it read the count before and it draws that mesh, which is given back to it with the ones before)
    taken = JO_SHARED(__jo_3d_shared_taken);
    if ((taken & JO_3D_SHARED_END) || (int)(taken - first) >= 0)
    {
        first = (taken & JO_3D_SHARED_END) || (int)(taken + 1 - given) >= 0 ? given : taken + 1;
        __jo_3d_shared_given = first;
        if (first == given)
            return (false);
    }
    __jo_3d_shared_points = __jo_3d_shared_meshes[first & (JO_3D_SHARED_MAX - 1)].points_before;
    bias = __jo_vdp1_depth_bias;
    for (; first != given; ++first)
    {
        item = &__jo_3d_shared_meshes[first & (JO_3D_SHARED_MAX - 1)];
        __jo_vdp1_depth_bias = item->depth_bias;
        if (!jo_3d_shared_draw_with(item->mesh, (jo_fixed (*)[3])item->matrix, item->rotation))
        {
            __jo_vdp1_depth_bias = bias;
            jo_3d_shared_draw_on_master(item);
        }
    }
    __jo_vdp1_depth_bias = bias;
    __jo_3d_shared_last_given = false;
    if (last)
        return (true);
    // (the slave CPU waited for a mesh meanwhile: more of them are left to it the next time. It still has some: less)
    wanted = __jo_3d_shared_given - JO_SHARED(__jo_3d_shared_taken);
    if (wanted == 0 && __jo_3d_shared_backlog < JO_3D_SHARED_BACKLOG_MAX)
        ++__jo_3d_shared_backlog;
    else if (wanted > JO_3D_SHARED_MARGIN && __jo_3d_shared_backlog > JO_3D_SHARED_BACKLOG_MIN)
        --__jo_3d_shared_backlog;
    return (true);
}

void                                        jo_3d_shared_mesh_draw(jo_3d_mesh * const mesh)
{
    jo_3d_shared_mesh                       *item;
    unsigned int                            taken;

#ifdef JO_DEBUG
    if (mesh == JO_NULL)
    {
        jo_core_error("mesh is null");
        return;
    }
#endif
    // (out of a list, a mesh too big for the slave CPU, no slave CPU, its command table full: drawn now)
    if (!__jo_3d_shared_open)
    {
        jo_3d_mesh_draw(mesh);
        return;
    }
    if (!__jo_3d_shared_prepared)
    {
        __jo_3d_shared_prepared = true;
        __jo_3d_master.matrix = JO_3D_CURRENT_MATRIX;
        jo_3d_batch_begin(&__jo_3d_master, &__jo_3d_batches[0], __jo_vdp1_current_window);
    }
    if (mesh->data.point_count > JO_3D_SLAVE_MAX_VERTICES || !__jo_core_is_slave_running() ||
        (__jo_3d_shared_given & JO_3D_SHARED_END) || ((taken = JO_SHARED(__jo_3d_shared_taken)) & JO_3D_SHARED_END))
    {
        jo_3d_shared_draw(mesh);
        __jo_3d_shared_last_given = false;
        return;
    }
    // (a mesh sorted with the one before it, that the master CPU drew: by the master CPU too)
    if (!__jo_3d_shared_last_given && jo_3d_shared_follows(mesh))
    {
        jo_3d_shared_draw(mesh);
        __jo_3d_shared_last_given = false;
        return;
    }
    // (the slave CPU never takes a mesh from the count of the meshes given, see jo_3d_shared_take_back(): that mesh would be
    // drawn twice, and the counts would never meet again. No list for this mesh then, never a wait without end)
    if ((int)(__jo_3d_shared_given - taken) < 0)
    {
#ifdef JO_DEBUG
        jo_core_error("The slave CPU took %d meshes, %d given", (int)taken, (int)__jo_3d_shared_given);
#endif
        jo_3d_shared_draw(mesh);
        __jo_3d_shared_last_given = false;
        return;
    }
    // (the ring full, meshes that follow each other: until the slave CPU drew one, or can't draw any more)
    while (__jo_3d_shared_given - taken >= JO_3D_SHARED_MAX)
    {
        jo_cpu_pause();
        taken = JO_SHARED(__jo_3d_shared_taken);
        if (taken & JO_3D_SHARED_END)
        {
            jo_3d_shared_draw(mesh);
            __jo_3d_shared_last_given = false;
            return;
        }
    }
    item = &__jo_3d_shared_meshes[__jo_3d_shared_given & (JO_3D_SHARED_MAX - 1)];
    jo_3d_copy_matrix(item->matrix, JO_3D_CURRENT_MATRIX);
    item->mesh = mesh;
    item->depth_bias = __jo_vdp1_depth_bias;
    item->points_before = __jo_3d_shared_points;
    item->rotation = JO_3D_CURRENT_ROTATION;
    __jo_3d_shared_points += mesh->data.point_count;
    __jo_3d_shared_last_given = true;
    if (!__jo_3d_shared_started)
    {
        __jo_3d_shared_started = true;
        jo_3d_slave_begin();
        ++__jo_3d_shared_given;
        jo_core_exec_on_slave(jo_3d_shared_slave_job);
        return;
    }
    ++__jo_3d_shared_given;
    // (the slave CPU has enough meshes waiting: the master CPU draws the last ones)
    if (__jo_3d_shared_given - taken >= __jo_3d_shared_backlog)
        jo_3d_shared_take_back(false);
}

/** @brief The error screen is shown in a list of meshes shared with the slave CPU: no more mesh for the slave CPU, and its
 *  job ends (it waits for the next mesh, and the frame of the error screen waits for it: the screen stayed black).
 *  jo_3d_shared_end() draws the meshes left, the next ones are drawn by the master CPU (internal usage, see core.c)
 */
void                                        __jo_3d_shared_stop(void)
{
    if (!__jo_3d_shared_open || !__jo_3d_shared_started || (__jo_3d_shared_given & JO_3D_SHARED_END))
        return;
    __jo_3d_shared_given |= JO_3D_SHARED_END;
    jo_core_wait_for_slave();
}

void                                        jo_3d_shared_end(void)
{
    unsigned int                            k;
    unsigned int                            taken;

    if (!__jo_3d_shared_open)
        return;
    __jo_3d_shared_open = false;
    if (!__jo_3d_shared_started)
    {
        __jo_3d_batches[0].ready = false;
        return;
    }
    // (no more mesh: the master CPU draws its half of the ones that wait)
    while (jo_3d_shared_take_back(true))
        ;
    k = __jo_3d_shared_given & ~JO_3D_SHARED_END;
    __jo_3d_shared_given = k | JO_3D_SHARED_END;
    jo_core_wait_for_slave();
    jo_3d_slave_end();
    // (the meshes that the full command table of the slave CPU left)
    taken = JO_SHARED(__jo_3d_shared_taken) & ~JO_3D_SHARED_END;
#ifdef JO_DEBUG
    // (the slave CPU never takes a mesh from the count of the meshes given, see jo_3d_shared_take_back(): it would be drawn
    // twice, and the counts would never meet again)
    if ((int)(k - taken) < 0)
        jo_core_error("The slave CPU took %d meshes, %d given", (int)taken, (int)k);
#endif
    for (; (int)(k - taken) > 0; ++taken)
        jo_3d_shared_draw_on_master(&__jo_3d_shared_meshes[taken & (JO_3D_SHARED_MAX - 1)]);
    __jo_3d_batches[0].ready = false;
    __jo_3d_shared_started = false;
    JO_ZERO(__jo_3d_shared_given);
    JO_ZERO(__jo_3d_shared_taken);
    JO_ZERO(__jo_3d_shared_points);
}

int                                         jo_3d_slave_get_max_commands(void)
{
    return (JO_3D_SLAVE_MAX_COMMANDS);
}

int                                         jo_3d_slave_get_max_vertices(void)
{
    return (JO_3D_SLAVE_MAX_VERTICES);
}

#endif /* !JO_COMPILE_WITH_DUAL_CPU_SUPPORT */

JO_LOW_WORK_RAM_CODE
void                                        jo_3d_init(void)
{
    register int		                    i;

    __jo_3d_matrix_level = 0;
    __jo_3d_matrix_overflow = 0;
    jo_3d_set_identity(JO_3D_CURRENT_MATRIX);
    JO_3D_CURRENT_ROTATION = true;
    __jo_3d_set_perspective(JO_DEG_TO_ANGLE(JO_3D_DEFAULT_PERSPECTIVE_ANGLE));
    __jo_3d_light_direction.x = JO_FIXED_0;
    __jo_3d_light_direction.y = JO_FIXED_0;
    __jo_3d_light_direction.z = JO_FIXED_1;
    __jo_3d_master.previous_polygon_z = JO_3D_NO_PREVIOUS_KEY;
    jo_3d_display_level(JO_3D_DEFAULT_DISPLAY_LEVEL);
    for (JO_ZERO(i); i < JO_MAX_SPRITE; ++i)
    {
        __jo_3d_tiles[i] = JO_NULL;
        __jo_3d_mipmaps[i] = JO_NULL;
        __jo_3d_texture_flags[i] = 0;
    }
    jo_memset(__jo_3d_tile_pool_used, 0, sizeof(__jo_3d_tile_pool_used));
    jo_memset(__jo_3d_mipmap_pool_used, 0, sizeof(__jo_3d_mipmap_pool_used));
    // (the cache of the tiles empty)
    for (JO_ZERO(i); i < JO_3D_TILE_CACHE_ENTRIES; ++i)
    {
        __jo_3d_tile_cache[i].texture = -1;
        __jo_3d_tile_cache[i].fine = -1;
    }
    JO_ZERO(__jo_3d_tile_cache_bottom);
    jo_memset(__jo_3d_tile_wanted, 0, sizeof(__jo_3d_tile_wanted));
    __jo_3d_tile_any_wanted = false;
}

/** @brief Convert integer vertices to fixed numbers
 *  @param vertices Vertices (input and output)
 *  @param count Vertex count
 */
static  __jo_force_inline void      __jo_to_fixed_vertices(jo_vertice * const vertices, int count)
{
    while (--count >= 0)
    {
        vertices[count].x <<= 16;
        vertices[count].y <<= 16;
        vertices[count].z <<= 16;
    }
}

void                        jo_3d_create_triangle(jo_3d_quad * const quad, jo_vertice * const vertices)
{
    static jo_3d_polygon          polygon[] = { { {JO_FIXED_0, JO_FIXED_1, JO_FIXED_0}, JO_3D_VERTICES(0, 1, 2, 2) } };

    __jo_to_fixed_vertices(vertices, 3);
    quad->data.point_count = 3;
    quad->data.points = (jo_pos3D_fixed *)vertices;
    quad->data.polygon_count = 1;
    quad->data.polygons = polygon;
    quad->data.attributes = &quad->attribute;
    // (all the fields: jo_3d_set_texture() and jo_3d_set_color() keep the light and transparency bits of the old ones)
    jo_memset(quad->data.attributes, 0, sizeof(*quad->data.attributes));
    quad->data.attributes->plane = JO_3D_DUAL_PLANE;
}

void                        jo_3d_create_plane(jo_3d_quad * const quad, jo_vertice * const vertices)
{
    static jo_3d_polygon          polygon[] = { { {JO_FIXED_0, JO_FIXED_1, JO_FIXED_0}, JO_3D_VERTICES(0, 1, 2, 3) } };

    __jo_to_fixed_vertices(vertices, 4);
    quad->data.point_count = 4;
    quad->data.points = (jo_pos3D_fixed *)vertices;
    quad->data.polygon_count = 1;
    quad->data.polygons = polygon;
    quad->data.attributes = &quad->attribute;
    // (all the fields: jo_3d_set_texture() and jo_3d_set_color() keep the light and transparency bits of the old ones)
    jo_memset(quad->data.attributes, 0, sizeof(*quad->data.attributes));
    quad->data.attributes->plane = JO_3D_DUAL_PLANE;
}

/** @brief Allocate a mesh
 *  @param point_count Vertex count
 *  @param polygon_count Polygon count
 *  @return Mesh (polygons and points not initialized, attributes: dual plane white polygons) or JO_NULL if out of memory
 */
static jo_3d_mesh           *jo_3d_allocate_mesh(const unsigned int point_count, const unsigned int polygon_count)
{
    unsigned int            i;
    jo_3d_mesh              *mesh;

    if ((mesh = (jo_3d_mesh *)jo_malloc_with_behaviour(sizeof(*mesh), JO_MALLOC_TRY_REUSE_SAME_BLOCK_SIZE)) == JO_NULL)
    {
#ifdef JO_DEBUG
        jo_core_error("Out of memory");
#endif
        return (JO_NULL);
    }
    mesh->data.point_count = point_count;
    mesh->data.polygon_count = polygon_count;
    mesh->data.points = (jo_pos3D_fixed *)jo_malloc_with_behaviour(point_count * sizeof(*mesh->data.points), JO_MALLOC_TRY_REUSE_SAME_BLOCK_SIZE);
    mesh->data.polygons = (jo_3d_polygon *)jo_malloc_with_behaviour(polygon_count * sizeof(*mesh->data.polygons), JO_MALLOC_TRY_REUSE_SAME_BLOCK_SIZE);
    mesh->data.attributes = (jo_3d_polygon_attribute *)jo_malloc_with_behaviour(polygon_count * sizeof(*mesh->data.attributes), JO_MALLOC_TRY_REUSE_SAME_BLOCK_SIZE);
    if (mesh->data.points == JO_NULL || mesh->data.polygons == JO_NULL || mesh->data.attributes == JO_NULL)
    {
#ifdef JO_DEBUG
        jo_core_error("Out of memory");
#endif
        if (mesh->data.points != JO_NULL)
            jo_free(mesh->data.points);
        if (mesh->data.polygons != JO_NULL)
            jo_free(mesh->data.polygons);
        if (mesh->data.attributes != JO_NULL)
            jo_free(mesh->data.attributes);
        jo_free(mesh);
        return (JO_NULL);
    }
    jo_memset(mesh->data.attributes, 0, polygon_count * sizeof(*mesh->data.attributes));
    for (JO_ZERO(i); i < polygon_count; ++i)
    {
        mesh->data.attributes[i].plane = JO_3D_DUAL_PLANE;
        jo_3d_set_mesh_polygon_color(mesh, JO_COLOR_White, i);
    }
    return (mesh);
}

void                        jo_3d_turn_quads_inside_out(jo_vertice * const vertices, const unsigned int quad_count)
{
    jo_vertice              *quad;
    jo_vertice              first;
    jo_vertice              third;
    unsigned int            i;

    for (JO_ZERO(i); i < quad_count; ++i)
    {
        quad = vertices + i * JO_3D_QUAD_VERTEX_COUNT;
        first = quad[0];
        third = quad[2];
        quad[0] = quad[1];
        quad[1] = first;
        quad[2] = quad[3];
        quad[3] = third;
    }
}

jo_3d_mesh                  *jo_3d_create_mesh_from_vertices_and_normals(const unsigned int quad_count, jo_vertice * const vertices, jo_vector * const normals)
{
    unsigned int            i;
    unsigned int            j;
    jo_3d_mesh              *mesh;

    if ((mesh = jo_3d_allocate_mesh(JO_MULT_BY_4(quad_count), quad_count)) == JO_NULL)
        return (JO_NULL);
    if (vertices != JO_NULL)
    {
        for (JO_ZERO(i); i < mesh->data.point_count; ++i)
        {
            mesh->data.points[i].x = jo_int2fixed(vertices[i].x);
            mesh->data.points[i].y = jo_int2fixed(vertices[i].y);
            mesh->data.points[i].z = jo_int2fixed(vertices[i].z);
        }
    }
    else
        jo_memset(mesh->data.points, 0, mesh->data.point_count * sizeof(*mesh->data.points));
    for (JO_ZERO(i); i < quad_count; ++i)
    {
        if (normals != JO_NULL)
        {
            mesh->data.polygons[i].normal.x = jo_int2fixed(normals[i].x);
            mesh->data.polygons[i].normal.y = jo_int2fixed(normals[i].y);
            mesh->data.polygons[i].normal.z = jo_int2fixed(normals[i].z);
        }
        else
        {
            mesh->data.polygons[i].normal.x = JO_FIXED_0;
            mesh->data.polygons[i].normal.y = JO_FIXED_1;
            mesh->data.polygons[i].normal.z = JO_FIXED_0;
        }
        // 4 vertices per quad
        for (JO_ZERO(j); j < 4; ++j)
            mesh->data.polygons[i].vertices[j] = JO_MULT_BY_4(i) + j;
    }
    return (mesh);
}

/** @brief Index of a vertex of a sphere created by jo_3d_create_sphere()
 *  @param stack Stack index (0: top pole, stacks: bottom pole)
 *  @param slice Slice index (0 to slices, where slices wraps to 0)
 *  @param slices Slice count
 *  @param stacks Stack count
 *  @return Vertex index
 */
static  __jo_force_inline unsigned short    jo_3d_sphere_vertex_index(const unsigned int stack, const unsigned int slice, const unsigned int slices, const unsigned int stacks)
{
    if (stack == 0)
        return (0);
    if (stack >= stacks)
        return ((stacks - 1) * slices + 1);
    return (1 + (stack - 1) * slices + (slice == slices ? 0 : slice));
}

/** @brief Direction of a point of a sphere (unit vector, Y goes down)
 *  @param latitude_sin Sine of the angle from the top pole
 *  @param latitude_cos Cosine of the angle from the top pole
 *  @param longitude Angle around the Y axis (0x10000 = 360 degrees)
 *  @param output Unit vector
 */
static void                 jo_3d_sphere_direction(const jo_fixed latitude_sin, const jo_fixed latitude_cos,
                                                   const jo_angle longitude, jo_pos3D_fixed *output)
{
    jo_fixed                s;
    jo_fixed                c;

    jo_sincos_angle(longitude, &s, &c);
    output->x = jo_fixed_mult(latitude_sin, c);
    output->y = -latitude_cos;
    output->z = jo_fixed_mult(latitude_sin, s);
}

/** @brief Advance the quotient and remainder of the longitude by one slice. */
static  __jo_force_inline void jo_3d_sphere_advance_longitude(unsigned int * const angle, unsigned int * const error,
                                                               const unsigned int step, const unsigned int remainder,
                                                               const unsigned int slices)
{
    *angle += step;
    *error += remainder;
    if (*error >= slices)
    {
        *error -= slices;
        ++*angle;
    }
}

jo_3d_mesh                  *jo_3d_create_sphere(const int radius, const unsigned int slices, const unsigned int stacks)
{
    jo_3d_mesh              *mesh;
    jo_pos3D_fixed          *p;
    jo_3d_polygon           *polygon;
    unsigned int            stack;
    unsigned int            slice;
    jo_fixed                r;
    jo_fixed                latitude_sin;
    jo_fixed                latitude_cos;
    unsigned int            step;
    unsigned int            remainder;
    unsigned int            half_angle;
    unsigned int            half_error;
    unsigned int            angle;
    unsigned int            error;
    // At most this many slices keep the original normal's unsigned numerator from wrapping.
    const bool              incremental = slices <= 0x8000;

#ifdef JO_DEBUG
    if (slices < 3 || stacks < 2)
    {
        jo_core_error("A sphere needs at least 3 slices and 2 stacks");
        return (JO_NULL);
    }
#endif
    if (slices < 3 || stacks < 2)
        return (JO_NULL);
    // Vertices are shared: the 2 poles and the (stacks - 1) rings
    if ((mesh = jo_3d_allocate_mesh((stacks - 1) * slices + 2, slices * stacks)) == JO_NULL)
        return (JO_NULL);
    step = 0x10000u / slices;
    remainder = 0x10000u - step * slices;
    // The normals start halfway through the first slice: floor(32768 / slices) == floor(step / 2).
    half_angle = step >> 1;
    half_error = 0x8000u - half_angle * slices;
    r = jo_int2fixed(radius);
    for (JO_ZERO(stack); stack <= stacks; ++stack)
    {
        jo_sincos_angle((jo_angle)((stack * 0x8000) / stacks), &latitude_sin, &latitude_cos);
        JO_ZERO(angle);
        JO_ZERO(error);
        for (JO_ZERO(slice); slice < slices; ++slice)
        {
            p = &mesh->data.points[jo_3d_sphere_vertex_index(stack, slice, slices, stacks)];
            jo_3d_sphere_direction(latitude_sin, latitude_cos, (jo_angle)(incremental ? angle : (slice * 0x10000) / slices), p);
            p->x = jo_fixed_mult(p->x, r);
            p->y = jo_fixed_mult(p->y, r);
            p->z = jo_fixed_mult(p->z, r);
            // Only one vertex for each pole
            if (stack == 0 || stack == stacks)
                break;
            if (incremental)
                jo_3d_sphere_advance_longitude(&angle, &error, step, remainder, slices);
        }
    }
    polygon = mesh->data.polygons;
    for (JO_ZERO(stack); stack < stacks; ++stack)
    {
        jo_sincos_angle((jo_angle)(((2 * stack + 1) * 0x8000) / (2 * stacks)), &latitude_sin, &latitude_cos);
        angle = half_angle;
        error = half_error;
        for (JO_ZERO(slice); slice < slices; ++slice, ++polygon)
        {
            // Clockwise seen from the outside (the quads near the poles are triangles)
            polygon->vertices[0] = jo_3d_sphere_vertex_index(stack, slice, slices, stacks);
            polygon->vertices[1] = jo_3d_sphere_vertex_index(stack, slice + 1, slices, stacks);
            polygon->vertices[2] = jo_3d_sphere_vertex_index(stack + 1, slice + 1, slices, stacks);
            polygon->vertices[3] = jo_3d_sphere_vertex_index(stack + 1, slice, slices, stacks);
            // Normal at the center of the quad
            jo_3d_sphere_direction(latitude_sin, latitude_cos,
                                   (jo_angle)(incremental ? angle : ((2 * slice + 1) * 0x10000) / (2 * slices)), &polygon->normal);
            if (incremental)
                jo_3d_sphere_advance_longitude(&angle, &error, step, remainder, slices);
        }
    }
    // Closed shape: the back faces are never visible
    for (JO_ZERO(slice); slice < mesh->data.polygon_count; ++slice)
        mesh->data.attributes[slice].plane = JO_3D_SINGLE_PLANE;
    return (mesh);
}

jo_3d_mesh                  *jo_3d_create_torus(const int radius, const int tube_radius, const unsigned int segments, const unsigned int sides)
{
    jo_3d_mesh              *mesh;
    jo_3d_polygon           *polygon;
    jo_pos3D_fixed          *p;
    jo_fixed                ring_sin;
    jo_fixed                ring_cos;
    jo_fixed                tube_sin;
    jo_fixed                tube_cos;
    jo_fixed                ring;
    unsigned int            segment;
    unsigned int            side;
    unsigned int            next_segment;
    unsigned int            next_side;

    if (segments < 3 || sides < 3)
    {
#ifdef JO_DEBUG
        jo_core_error("A torus needs at least 3 segments and 3 sides");
#endif
        return (JO_NULL);
    }
    // The vertices are shared: a ring of sides points for each segment
    if ((mesh = jo_3d_allocate_mesh(segments * sides, segments * sides)) == JO_NULL)
        return (JO_NULL);
    p = mesh->data.points;
    for (JO_ZERO(segment); segment < segments; ++segment)
    {
        jo_sincos_angle((jo_angle)((segment * JO_ANGLE_TURN) / segments), &ring_sin, &ring_cos);
        for (JO_ZERO(side); side < sides; ++side, ++p)
        {
            jo_sincos_angle((jo_angle)((side * JO_ANGLE_TURN) / sides), &tube_sin, &tube_cos);
            ring = jo_int2fixed(radius) + tube_radius * tube_cos;
            p->x = jo_fixed_mult(ring, ring_cos);
            p->y = tube_radius * tube_sin;
            p->z = jo_fixed_mult(ring, ring_sin);
        }
    }
    polygon = mesh->data.polygons;
    for (JO_ZERO(segment); segment < segments; ++segment)
    {
        next_segment = segment + 1 < segments ? segment + 1 : 0;
        jo_sincos_angle((jo_angle)(((2 * segment + 1) * JO_ANGLE_TURN) / (2 * segments)), &ring_sin, &ring_cos);
        for (JO_ZERO(side); side < sides; ++side, ++polygon)
        {
            next_side = side + 1 < sides ? side + 1 : 0;
            // Clockwise seen from the outside
            polygon->vertices[0] = (unsigned short)(segment * sides + side);
            polygon->vertices[1] = (unsigned short)(next_segment * sides + side);
            polygon->vertices[2] = (unsigned short)(next_segment * sides + next_side);
            polygon->vertices[3] = (unsigned short)(segment * sides + next_side);
            // Normal at the center of the quad: across the tube
            jo_sincos_angle((jo_angle)(((2 * side + 1) * JO_ANGLE_TURN) / (2 * sides)), &tube_sin, &tube_cos);
            polygon->normal.x = jo_fixed_mult(tube_cos, ring_cos);
            polygon->normal.y = tube_sin;
            polygon->normal.z = jo_fixed_mult(tube_cos, ring_sin);
        }
    }
    // Closed shape: the back faces are never visible
    for (JO_ZERO(side); side < mesh->data.polygon_count; ++side)
        mesh->data.attributes[side].plane = JO_3D_SINGLE_PLANE;
    return (mesh);
}

#ifdef JO_COMPILE_WITH_3D_CEL_SHADING_SUPPORT

/*
** Outlines of the cel shading (jo_3d_draw_outline()): the edges between a polygon facing the camera and a polygon facing
** away (the silhouette, and the open edges of a polygon facing the camera), drawn by the VDP1 as lines over the polygons
** of the object. The edges are found once (jo_3d_create_outline()); each frame, the facing of each polygon is the sign of
** the cross product of its diagonals on the screen (as the polygon loop), with the vertices transformed by the drawing of
** the object just before (the vertices of the master CPU).
*/

/** @brief The second polygon of an open edge */
# define JO_3D_OUTLINE_NO_POLYGON           (0xFFFF)
/** @brief Facing of a polygon (jo_3d_outline.facing): away from the camera, to the camera, unknown (a vertex behind the
 *  near plane or far outside of the screen: its position on the screen is not computed) */
# define JO_3D_OUTLINE_BACK                 (0)
# define JO_3D_OUTLINE_FRONT                (1)
# define JO_3D_OUTLINE_UNKNOWN              (2)
/** @brief The vertex codes that leave the facing unknown */
# define JO_3D_OUTLINE_UNKNOWN_CODES        (JO_3D_CODE_NEAR | JO_3D_CODE_GUARD | JO_3D_CODE_VIEW)
/** @brief Sort keys the lines are nearer than the nearest point of their polygon facing the camera (drawn over it) */
# define JO_3D_OUTLINE_DEPTH_OFFSET         (1)
/** @brief Thickest line (pixels) */
# define JO_3D_OUTLINE_MAX_THICKNESS        (2)
/** @brief The draw mode of the lines: one RGB color */
# define JO_3D_OUTLINE_DRAW_MODE            (JO_VDP1_COLOR_MODE_RGB | JO_VDP1_END_CODE_DISABLE | JO_VDP1_TRANSPARENT_PIXEL_DISABLE)

/** @brief An edge of 2 polygons (sort key of the edges: the 2 vertices, the smallest one in the high half) */
typedef struct
{
    unsigned int                            key;
    unsigned short                          polygon;
}                                           jo_3d_outline_side;

/** @brief Sort the sides of the edges by their key (heap sort: no recursion, no memory, at the creation only) */
static void                                 jo_3d_outline_sort(jo_3d_outline_side * const sides, const unsigned int count)
{
    jo_3d_outline_side                      tmp;
    unsigned int                            start;
    unsigned int                            end;
    unsigned int                            root;
    unsigned int                            child;

    if (count < 2)
        return;
    for (start = JO_DIV_BY_2(count); start-- > 0;)
        for (root = start; (child = JO_MULT_BY_2(root) + 1) < count; root = child)
        {
            if (child + 1 < count && sides[child + 1].key > sides[child].key)
                ++child;
            if (sides[root].key >= sides[child].key)
                break;
            tmp = sides[root];
            sides[root] = sides[child];
            sides[child] = tmp;
        }
    for (end = count - 1; end > 0; --end)
    {
        tmp = sides[0];
        sides[0] = sides[end];
        sides[end] = tmp;
        for (root = 0; (child = JO_MULT_BY_2(root) + 1) < end; root = child)
        {
            if (child + 1 < end && sides[child + 1].key > sides[child].key)
                ++child;
            if (sides[root].key >= sides[child].key)
                break;
            tmp = sides[root];
            sides[root] = sides[child];
            sides[child] = tmp;
        }
    }
}

JO_LOW_WORK_RAM_CODE
jo_3d_outline                               *jo_3d_create_outline(const jo_3d_polygon_data * const pdata)
{
    jo_3d_outline                           *outline;
    jo_3d_outline_side                      *sides;
    unsigned int                            side_count;
    unsigned int                            i;
    unsigned int                            j;
    unsigned int                            k;
    unsigned int                            a;
    unsigned int                            b;
    const unsigned short                    *v;

    if (pdata == JO_NULL || pdata->polygons == JO_NULL || pdata->polygon_count == 0 || pdata->polygon_count >= JO_3D_OUTLINE_NO_POLYGON)
        return (JO_NULL);
    // The 4 sides of each polygon (3 for a triangle: its last 2 vertices are the same), sorted by their 2 vertices: the
    // sides of an edge are next to each other
    sides = (jo_3d_outline_side *)jo_malloc(JO_MULT_BY_4(pdata->polygon_count) * sizeof(jo_3d_outline_side));
    if (sides == JO_NULL)
        return (JO_NULL);
    JO_ZERO(side_count);
    for (JO_ZERO(i); i < pdata->polygon_count; ++i)
    {
        v = pdata->polygons[i].vertices;
        for (JO_ZERO(j); j < 4; ++j)
        {
            a = v[j];
            b = v[(j + 1) & 3];
            if (a == b)
                continue;
            sides[side_count].key = a < b ? JO_MULT_BY_65536(a) | b : JO_MULT_BY_65536(b) | a;
            sides[side_count++].polygon = (unsigned short)i;
        }
    }
    jo_3d_outline_sort(sides, side_count);
    // One edge for each key of 2 polygons or more: its first 2 (a fin: its other polygons are ignored). A side of one
    // polygon (an open edge) is not outlined: the end of a part pushed into another one (a leg in a body)
    JO_ZERO(k);
    for (JO_ZERO(i); i < side_count; i = j)
    {
        for (j = i + 1; j < side_count && sides[j].key == sides[i].key; ++j)
            ;
        if (j > i + 1)
            ++k;
    }
    outline = (jo_3d_outline *)jo_malloc(sizeof(jo_3d_outline) + k * sizeof(jo_3d_outline_edge) + pdata->polygon_count);
    if (outline == JO_NULL)
    {
        jo_free(sides);
        return (JO_NULL);
    }
    outline->edges = (jo_3d_outline_edge *)(outline + 1);
    outline->facing = (unsigned char *)(outline->edges + k);
    outline->edge_count = k;
    outline->polygons = pdata->polygons;
    outline->polygon_count = pdata->polygon_count;
    JO_ZERO(k);
    for (JO_ZERO(i); i < side_count; i = j)
    {
        for (j = i + 1; j < side_count && sides[j].key == sides[i].key; ++j)
            ;
        if (j == i + 1)
            continue;
        outline->edges[k].a = (unsigned short)JO_DIV_BY_65536(sides[i].key);
        outline->edges[k].b = (unsigned short)(sides[i].key & JO_3D_INDEX_LOW_MASK);
        outline->edges[k].p = sides[i].polygon;
        outline->edges[k].q = sides[i + 1].polygon;
        ++k;
    }
    jo_free(sides);
    return (outline);
}

void                                        jo_3d_free_outline(jo_3d_outline * const outline)
{
    jo_free(outline);
}

/** @brief A position packed as in a VDP1 command (x in the high half) moved by one pixel */
# define JO_3D_OUTLINE_STEP_X               (0x10000)
# define JO_3D_OUTLINE_STEP_Y               (1)
# define JO_3D_OUTLINE_Y_MASK               (0xFFFF)

/** @brief A packed position moved by a step (y moved alone: no carry into x when it wraps) */
static  __jo_force_inline unsigned int      jo_3d_outline_moved(const int xy, const int step)
{
    if (step == JO_3D_OUTLINE_STEP_Y)
        return (((unsigned int)xy & ~JO_3D_OUTLINE_Y_MASK) | ((unsigned int)(xy + step) & JO_3D_OUTLINE_Y_MASK));
    return ((unsigned int)(xy + step));
}

/** @brief Write the command of an edge of the outline: a line (step 0), or a polygon one pixel wide (a, b, b + step,
 *  a + step: the VDP1 draws its 2 long sides, a line 2 pixels thick in one command)
 *  @return false if the command table is full
 */
static  __jo_force_inline bool              jo_3d_outline_command(jo_vdp1_command * const commands, unsigned short * const keys,
                                                                  const unsigned int reserved, unsigned int * const used,
                                                                  const int a, const int b, const int step,
                                                                  const unsigned short key, const unsigned int mode_color)
{
    jo_3d_command_word                      *words;

    if (*used >= reserved)
        return (false);
    keys[*used] = key;
    words = (jo_3d_command_word *)&commands[(*used)++];
    words[0] = (unsigned int)(step == 0 ? JO_VDP1_CMD_LINE : JO_VDP1_CMD_POLYGON) << 16;
    words[1] = mode_color;
    JO_ZERO(words[2]);
    words[3] = (unsigned int)a;
    words[4] = (unsigned int)b;
    words[5] = jo_3d_outline_moved(b, step);
    words[6] = jo_3d_outline_moved(a, step);
    JO_ZERO(words[7]);
    return (true);
}

/** @brief Check if polygon data has the polygons of an outline: the same ones, or a copy with the same vertices (the
 *  polygon data of a vertex animation, see jo_3d_model_draw_morph(): its own normals)
 */
static bool                                 jo_3d_is_outline_of(const jo_3d_outline * const outline, const jo_3d_polygon_data * const pdata)
{
    const unsigned short                    *a;
    const unsigned short                    *b;
    unsigned int                            i;
    register unsigned int                   k;

    if (pdata == JO_NULL || outline == JO_NULL || pdata->polygon_count != outline->polygon_count)
        return (false);
    if (pdata->polygons == outline->polygons)
        return (true);
    // (once per draw: the vertices of the first and the last polygons)
    for (JO_ZERO(i); i < outline->polygon_count; i += outline->polygon_count - 1)
    {
        a = pdata->polygons[i].vertices;
        b = outline->polygons[i].vertices;
        for (JO_ZERO(k); k < 4; ++k)
            if (a[k] != b[k])
                return (false);
        if (outline->polygon_count == 1)
            break;
    }
    return (true);
}

int                                         jo_3d_draw_outline(jo_3d_outline * const outline, const jo_color color, const int thickness)
{
    const jo_3d_polygon_data                *pdata;
    const jo_3d_cpu_context                 *ctx;
    const jo_3d_vertex                      *v[4];
    const jo_3d_vertex                      *va;
    const jo_3d_vertex                      *vb;
    const jo_3d_outline_edge                *e;
    const jo_3d_outline_edge                *end;
    unsigned char                           *facing;
    jo_vdp1_command                         *commands;
    unsigned short                          *keys;
    unsigned int                            reserved;
    unsigned int                            used;
    unsigned int                            i;
    unsigned int                            codes;
    unsigned int                            mode_color;
    unsigned int                            fp;
    unsigned int                            fq;
    const unsigned short                    *front_vertices;
    jo_fixed                                z;
    int                                     cross;
    int                                     key;
    int                                     step;
    bool                                    front;

    // (the vertices of the CPU are those of the object drawn last only, just after it is drawn)
    pdata = __jo_3d_outline_last_drawn;
    __jo_3d_outline_last_drawn = JO_NULL;
    if (!jo_3d_is_outline_of(outline, pdata))
        return (0);
    ctx = &__jo_3d_master;
    facing = outline->facing;
    for (JO_ZERO(i); i < pdata->polygon_count; ++i)
    {
        v[0] = &ctx->vertices[pdata->polygons[i].vertices[0]];
        v[1] = &ctx->vertices[pdata->polygons[i].vertices[1]];
        v[2] = &ctx->vertices[pdata->polygons[i].vertices[2]];
        v[3] = &ctx->vertices[pdata->polygons[i].vertices[3]];
        codes = JO_3D_VERTEX_CODE(v[0]) | JO_3D_VERTEX_CODE(v[1]) | JO_3D_VERTEX_CODE(v[2]) | JO_3D_VERTEX_CODE(v[3]);
        if (codes & JO_3D_OUTLINE_UNKNOWN_CODES)
        {
            facing[i] = JO_3D_OUTLINE_UNKNOWN;
            continue;
        }
        // (a dual plane polygon faces the camera on both sides: its open edges are outlined)
        if (pdata->attributes[i].plane != JO_3D_SINGLE_PLANE)
        {
            facing[i] = JO_3D_OUTLINE_FRONT;
            continue;
        }
        cross = (JO_3D_VERTEX_X(v[2]) - JO_3D_VERTEX_X(v[0])) * (JO_3D_VERTEX_Y(v[3]) - JO_3D_VERTEX_Y(v[1])) -
                (JO_3D_VERTEX_X(v[3]) - JO_3D_VERTEX_X(v[1])) * (JO_3D_VERTEX_Y(v[2]) - JO_3D_VERTEX_Y(v[0]));
        front = ctx->mirror ? cross <= 0 : cross >= 0;
        facing[i] = front ? JO_3D_OUTLINE_FRONT : JO_3D_OUTLINE_BACK;
    }
    commands = __jo_vdp1_reserve_commands(JO_3D_RESERVE_ALL_COMMANDS, &keys, &reserved);
    JO_ZERO(used);
    mode_color = ((unsigned int)(JO_3D_OUTLINE_DRAW_MODE | ctx->clip_mode) << 16) | (unsigned short)(color | JO_COLOR_SATURN_MSB);
    for (e = outline->edges, end = e + outline->edge_count; e < end; ++e)
    {
        fp = facing[e->p];
        fq = facing[e->q];
        // The silhouette: one side to the camera, the other one away (unknown: not drawn)
        if (fp == fq || fp == JO_3D_OUTLINE_UNKNOWN || fq == JO_3D_OUTLINE_UNKNOWN)
            continue;
        va = &ctx->vertices[e->a];
        vb = &ctx->vertices[e->b];
        // Sorted in front of the nearest point of its polygon facing the camera: the polygon (sorted on its center,
        // nearer than the edge on the silhouette of a round shape) was drawn over the line
        front_vertices = pdata->polygons[fp == JO_3D_OUTLINE_FRONT ? e->p : e->q].vertices;
        z = JO_MIN(JO_MIN(JO_3D_VERTEX_Z(&ctx->vertices[front_vertices[0]]), JO_3D_VERTEX_Z(&ctx->vertices[front_vertices[1]])),
                   JO_MIN(JO_3D_VERTEX_Z(&ctx->vertices[front_vertices[2]]), JO_3D_VERTEX_Z(&ctx->vertices[front_vertices[3]])));
        key = JO_FIXED_TO_INT(z) + *ctx->depth_bias - JO_3D_OUTLINE_DEPTH_OFFSET;
        key = key < 0 ? 0 : (key > JO_VDP1_MAX_KEY ? JO_VDP1_MAX_KEY : key);
        // 2 pixels: one pixel more below a line more horizontal than vertical, on the right of the others
        JO_ZERO(step);
        if (thickness >= JO_3D_OUTLINE_MAX_THICKNESS)
            step = JO_ABS(JO_3D_VERTEX_X(vb) - JO_3D_VERTEX_X(va)) > JO_ABS(JO_3D_VERTEX_Y(vb) - JO_3D_VERTEX_Y(va)) ? JO_3D_OUTLINE_STEP_Y :
                   JO_3D_OUTLINE_STEP_X;
        if (!jo_3d_outline_command(commands, keys, reserved, &used, va->xy, vb->xy, step, (unsigned short)key, mode_color))
            break;
    }
    __jo_vdp1_commit_commands(used);
    return ((int)used);
}

#endif /* JO_COMPILE_WITH_3D_CEL_SHADING_SUPPORT */

void                        jo_3d_free_mesh(const jo_3d_mesh * const mesh)
{
#ifdef JO_DEBUG
    if (mesh == JO_NULL)
    {
        jo_core_error("mesh is null");
        return ;
    }
#endif
    // (the caches of the tints and of the environment maps: a new mesh at the same address got the copies of the freed
    // one, 16 meshes freed and the tints did not work anymore)
    __jo_3d_forget_tint(&mesh->data);
    __jo_3d_forget_environment(&mesh->data);
#ifdef JO_COMPILE_WITH_3D_SMOOTH_LIGHT_SUPPORT
    jo_3d_set_mesh_smooth_light(mesh, false);
#endif
    jo_3d_free_polygon_indexes(&mesh->data);
    jo_free(mesh->data.points);
    jo_free(mesh->data.polygons);
    jo_free(mesh->data.attributes);
    jo_free(mesh);
}

void                        jo_3d_create_cube(jo_3d_quad * const array, jo_vertice * const vertices)
{
    jo_3d_create_plane(array, vertices);
    jo_3d_create_plane(array + 1, vertices + 4);
    jo_3d_create_plane(array + 2, vertices + 8);
    jo_3d_create_plane(array + 3, vertices + 12);
    jo_3d_create_plane(array + 4, vertices + 16);
    jo_3d_create_plane(array + 5, vertices + 20);
}

void                        jo_3d_set_high_speed_shrink(const bool enabled)
{
    __jo_3d_high_speed_shrink = enabled ? JO_VDP1_HIGH_SPEED_SHRINK : 0;
}

/** @brief The sort of a polygon kept when its texture, its color or its wireframe mode changes: the sort it has (given by
 *  jo_3d_set_mesh_polygon_sort() or by its model), JO_3D_SORT_CENTER for a polygon that never had a texture or a color (a
 *  new mesh: its attributes are cleared, no command yet)
 *  @param attribute Attribute of the polygon
 *  @return JO_3D_SORT_xxx
 */
static  __jo_force_inline unsigned char     jo_3d_kept_sort(const jo_3d_polygon_attribute * const attribute)
{
    return ((unsigned char)(attribute->direction != 0 ? attribute->sort & JO_3D_SORT_MASK : JO_3D_SORT_CENTER));
}

/** @brief Draw mode options kept when the texture, the color or the wireframe mode of a polygon changes
 *  @param attribute Attribute of the polygon
 *  @param textured The new polygon is textured (the high speed shrink only applies to the textures)
 *  @return The screen doors, the half transparency and the high speed shrink of the polygon (lost before: only the screen
 *          doors were kept, a jo_3d_set_mesh_transparency() before a jo_3d_set_mesh_texture() was lost)
 */
static unsigned short       jo_3d_kept_draw_mode(const jo_3d_polygon_attribute * const attribute, const bool textured)
{
    unsigned short          kept;

    kept = attribute->draw_mode & JO_VDP1_MESH;
    if ((attribute->draw_mode & 7) == JO_VDP1_COLOR_CALC_HALF_TRANSPARENT)
        kept |= JO_VDP1_COLOR_CALC_HALF_TRANSPARENT;
    if (textured)
        kept |= attribute->draw_mode & JO_VDP1_HIGH_SPEED_SHRINK;
    return (kept);
}

/** @brief The field of a polygon attribute changed by jo_3d_set_polygon_flag() */
typedef enum
{
    JO_3D_POLYGON_DRAW_MODE,
    JO_3D_POLYGON_SORT
}                           jo_3d_polygon_field;

/** @brief Add or remove a flag of a polygon (its draw mode or its sort: the light) */
static __jo_force_inline void   jo_3d_set_polygon_flag(jo_3d_polygon_attribute * const attribute, const jo_3d_polygon_field field,
                                                       const unsigned short flag, const bool enabled)
{
    if (field == JO_3D_POLYGON_DRAW_MODE)
    {
        if (enabled)
            JO_ADD_FLAG(attribute->draw_mode, flag);
        else
            JO_REMOVE_FLAG(attribute->draw_mode, flag);
    }
    else if (enabled)
        JO_ADD_FLAG(attribute->sort, flag);
    else
        JO_REMOVE_FLAG(attribute->sort, flag);
}

/** @brief Add or remove a flag of all the polygons of a mesh */
static void                 jo_3d_set_mesh_flag(jo_3d_mesh * const mesh, const jo_3d_polygon_field field, const unsigned short flag,
                                                const bool enabled)
{
    unsigned int            i;

    for (JO_ZERO(i); i < mesh->data.polygon_count; ++i)
        jo_3d_set_polygon_flag(&mesh->data.attributes[i], field, flag, enabled);
}

void                        jo_3d_set_mesh_polygon_sort(jo_3d_mesh * const mesh, const unsigned char sort, const unsigned int index)
{
#ifdef JO_DEBUG
    if (mesh == JO_NULL)
    {
        jo_core_error("mesh is null");
        return ;
    }
    if (index >= mesh->data.polygon_count)
    {
        jo_core_error("index (%d) is too high (max=%d)", (int)index, (int)mesh->data.polygon_count);
        return ;
    }
#endif
    jo_3d_set_attribute_sort(&mesh->data.attributes[index], sort);
}

void                        jo_3d_set_mesh_sort(jo_3d_mesh * const mesh, const unsigned char sort)
{
    unsigned int            i;

#ifdef JO_DEBUG
    if (mesh == JO_NULL)
    {
        jo_core_error("mesh is null");
        return ;
    }
#endif
    for (JO_ZERO(i); i < mesh->data.polygon_count; ++i)
        jo_3d_set_attribute_sort(&mesh->data.attributes[i], sort);
}

void                        jo_3d_set_mesh_polygon_transparency(jo_3d_mesh * const mesh, const bool enabled, const unsigned int index)
{
#ifdef JO_DEBUG
    if (mesh == JO_NULL)
    {
        jo_core_error("mesh is null");
        return ;
    }
    if (index >= mesh->data.polygon_count)
    {
        jo_core_error("index (%d) is too high (max=%d)", (int)index, (int)mesh->data.polygon_count);
        return ;
    }
#endif
    jo_3d_set_polygon_flag(&mesh->data.attributes[index], JO_3D_POLYGON_DRAW_MODE, JO_VDP1_COLOR_CALC_HALF_TRANSPARENT, enabled);
}


void                        jo_3d_set_mesh_transparency(jo_3d_mesh * const mesh, const bool enabled)
{
#ifdef JO_DEBUG
    if (mesh == JO_NULL)
    {
        jo_core_error("mesh is null");
        return ;
    }
#endif
    jo_3d_set_mesh_flag(mesh, JO_3D_POLYGON_DRAW_MODE, JO_VDP1_COLOR_CALC_HALF_TRANSPARENT, enabled);
}

void                        jo_3d_set_mesh_polygon_screen_doors(jo_3d_mesh * const mesh, const bool enabled, const unsigned int index)
{
#ifdef JO_DEBUG
    if (mesh == JO_NULL)
    {
        jo_core_error("mesh is null");
        return ;
    }
    if (index >= mesh->data.polygon_count)
    {
        jo_core_error("index (%d) is too high (max=%d)", (int)index, (int)mesh->data.polygon_count);
        return ;
    }
#endif
    jo_3d_set_polygon_flag(&mesh->data.attributes[index], JO_3D_POLYGON_DRAW_MODE, JO_VDP1_MESH, enabled);
}

void                        jo_3d_set_mesh_polygon_gouraud(jo_3d_mesh * const mesh, const unsigned short table, const unsigned int index)
{
#ifdef JO_DEBUG
    if (mesh == JO_NULL)
    {
        jo_core_error("mesh is null");
        return ;
    }
    if (index >= mesh->data.polygon_count)
    {
        jo_core_error("index (%d) is too high (max=%d)", (int)index, (int)mesh->data.polygon_count);
        return ;
    }
#endif
    mesh->data.attributes[index].gouraud_table = table;
    if (table != JO_VDP1_NO_GOURAUD)
        JO_ADD_FLAG(mesh->data.attributes[index].draw_mode, JO_VDP1_COLOR_CALC_GOURAUD);
    else
        JO_REMOVE_FLAG(mesh->data.attributes[index].draw_mode, JO_VDP1_COLOR_CALC_GOURAUD);
}

unsigned short              jo_3d_set_mesh_gouraud(jo_3d_mesh * const mesh, const jo_color * const tables)
{
    unsigned short          adr;
    unsigned int            i;

#ifdef JO_DEBUG
    if (mesh == JO_NULL)
    {
        jo_core_error("mesh is null");
        return (0);
    }
#endif
    if (mesh->data.polygon_count == 0 || (adr = jo_3d_add_gouraud_tables(tables, mesh->data.polygon_count)) == 0)
        return (0);
    for (JO_ZERO(i); i < mesh->data.polygon_count; ++i)
        jo_3d_set_mesh_polygon_gouraud(mesh, (unsigned short)(adr + i), i);
    return (adr);
}

void                        jo_3d_set_mesh_polygon_high_speed_shrink(jo_3d_mesh * const mesh, const bool enabled, const unsigned int index)
{
#ifdef JO_DEBUG
    if (mesh == JO_NULL)
    {
        jo_core_error("mesh is null");
        return ;
    }
    if (index >= mesh->data.polygon_count)
    {
        jo_core_error("index (%d) is too high (max=%d)", (int)index, (int)mesh->data.polygon_count);
        return ;
    }
#endif
    jo_3d_set_polygon_flag(&mesh->data.attributes[index], JO_3D_POLYGON_DRAW_MODE, JO_VDP1_HIGH_SPEED_SHRINK, enabled);
}

void                        jo_3d_set_mesh_high_speed_shrink(jo_3d_mesh * const mesh, const bool enabled)
{
#ifdef JO_DEBUG
    if (mesh == JO_NULL)
    {
        jo_core_error("mesh is null");
        return ;
    }
#endif
    jo_3d_set_mesh_flag(mesh, JO_3D_POLYGON_DRAW_MODE, JO_VDP1_HIGH_SPEED_SHRINK, enabled);
}

void                        jo_3d_set_mesh_screen_doors(jo_3d_mesh * const mesh, const bool enabled)
{
#ifdef JO_DEBUG
    if (mesh == JO_NULL)
    {
        jo_core_error("mesh is null");
        return ;
    }
#endif
    jo_3d_set_mesh_flag(mesh, JO_3D_POLYGON_DRAW_MODE, JO_VDP1_MESH, enabled);
}

void                        jo_3d_set_mesh_polygon_light(jo_3d_mesh * const mesh, const bool enabled, const unsigned int index)
{
#ifdef JO_DEBUG
    if (mesh == JO_NULL)
    {
        jo_core_error("mesh is null");
        return ;
    }
    if (index >= mesh->data.polygon_count)
    {
        jo_core_error("index (%d) is too high (max=%d)", (int)index, (int)mesh->data.polygon_count);
        return ;
    }
#endif
    jo_3d_set_polygon_flag(&mesh->data.attributes[index], JO_3D_POLYGON_SORT, JO_3D_USE_LIGHT, enabled);
}

void                        jo_3d_set_mesh_light(jo_3d_mesh * const mesh, const bool enabled)
{
#ifdef JO_DEBUG
    if (mesh == JO_NULL)
    {
        jo_core_error("mesh is null");
        return ;
    }
#endif
    jo_3d_set_mesh_flag(mesh, JO_3D_POLYGON_SORT, JO_3D_USE_LIGHT, enabled);
}

#ifdef JO_COMPILE_WITH_3D_SMOOTH_LIGHT_SUPPORT
/*
** Light at the vertices (see jo_3d_set_mesh_smooth_light())
*/

bool                        jo_3d_set_smooth_light_tables(const unsigned int polygons)
{
    unsigned short          tables;

    if (polygons <= __jo_3d_smooth_tables_per_frame)
        return (true);
    // (the old tables: drawn by the frames in progress, given back when they are the last sprite)
    if (__jo_3d_smooth_tables != 0)
        jo_3d_free_gouraud_tables(__jo_3d_smooth_tables, __jo_3d_smooth_tables_per_frame * JO_3D_CLIP_GOURAUD_SETS);
    JO_ZERO(__jo_3d_smooth_tables_per_frame);
    tables = jo_3d_add_gouraud_tables(JO_NULL, polygons * JO_3D_CLIP_GOURAUD_SETS);
    __jo_3d_smooth_tables = tables;
    if (tables == 0)
        return (false);
    __jo_3d_smooth_tables_per_frame = polygons;
    JO_ZERO(__jo_3d_smooth_table_base);
    __jo_3d_master.smooth_table_first = 0;
    JO_ZERO(__jo_3d_master.smooth_table_count);
    return (true);
}

/** @brief The normal of each point of a mesh: the mean of the normals of its lit polygons (JO_NULL: out of memory) */
static jo_pos3D_fixed       *jo_3d_vertex_normals(const jo_3d_polygon_data * const pdata)
{
    jo_pos3D_fixed          *normals;
    jo_pos3D_fixed          n;
    const unsigned short    *v;
    unsigned int            i;
    unsigned int            j;

    normals = (jo_pos3D_fixed *)jo_malloc(pdata->point_count * sizeof(jo_pos3D_fixed));
    if (normals == JO_NULL)
        return (JO_NULL);
    jo_memset(normals, 0, pdata->point_count * sizeof(jo_pos3D_fixed));
    for (JO_ZERO(i); i < pdata->polygon_count; ++i)
    {
        if (!(pdata->attributes[i].sort & JO_3D_USE_LIGHT))
            continue;
        n = pdata->polygons[i].normal;
        jo_3d_normalize(&n);
        v = pdata->polygons[i].vertices;
        for (JO_ZERO(j); j < 4; ++j)
        {
            // (a triangle repeats its last vertex: counted once)
            if (v[j] >= pdata->point_count || (j > 0 && v[j] == v[j - 1]) || (j == 3 && v[j] == v[0]))
                continue;
            normals[v[j]].x += n.x;
            normals[v[j]].y += n.y;
            normals[v[j]].z += n.z;
        }
    }
    for (JO_ZERO(i); i < pdata->point_count; ++i)
        jo_3d_normalize(&normals[i]);
    return (normals);
}

bool                        jo_3d_set_mesh_smooth_light(const jo_3d_mesh * const mesh, const bool enabled)
{
    jo_3d_smooth_light      *free_slot;
    jo_pos3D_fixed          *normals;
    int                     k;

#ifdef JO_DEBUG
    if (mesh == JO_NULL)
    {
        jo_core_error("mesh is null");
        return (false);
    }
#endif
    free_slot = JO_NULL;
    for (JO_ZERO(k); k < JO_3D_SMOOTH_LIGHT_MESHES; ++k)
    {
        if (__jo_3d_smooth_lights[k].key == &mesh->data)
        {
            if (enabled)
                return (true);
            jo_free(__jo_3d_smooth_lights[k].normals);
            __jo_3d_smooth_lights[k].key = JO_NULL;
            --__jo_3d_smooth_light_count;
            return (true);
        }
        if (free_slot == JO_NULL && __jo_3d_smooth_lights[k].key == JO_NULL)
            free_slot = &__jo_3d_smooth_lights[k];
    }
    if (!enabled)
        return (true);
    if (free_slot == JO_NULL || !jo_3d_set_smooth_light_tables(mesh->data.polygon_count))
        return (false);
    normals = jo_3d_vertex_normals(&mesh->data);
    if (normals == JO_NULL)
        return (false);
    free_slot->normals = normals;
    free_slot->point_count = mesh->data.point_count;
    free_slot->key = &mesh->data;
    ++__jo_3d_smooth_light_count;
    return (true);
}
#endif

void                        jo_3d_set_mesh_polygon_texture(jo_3d_mesh * const mesh, const int sprite_id, const unsigned int index)
{
    bool                    use_light;
    unsigned short          kept;

#ifdef JO_DEBUG
    if (mesh == JO_NULL)
    {
        jo_core_error("mesh is null");
        return ;
    }
    if (index >= mesh->data.polygon_count)
    {
        jo_core_error("index (%d) is too high (max=%d)", (int)index, (int)mesh->data.polygon_count);
        return ;
    }
    if (sprite_id < 0)
    {
        jo_core_error("Wrong sprite id (%d)", sprite_id);
        return ;
    }
    if (__JO_SPRITE_IS_MISSING(sprite_id))
        return ;
#endif
    use_light = (mesh->data.attributes[index].sort & JO_3D_USE_LIGHT) != 0;
    kept = jo_3d_kept_draw_mode(&mesh->data.attributes[index], true);
    mesh->data.attributes[index].sort = jo_3d_kept_sort(&mesh->data.attributes[index]) | JO_VDP1_DIRECTION_OPTIONS(JO_VDP1_SPRITE_NO_FLIP) |
                                        JO_3D_NO_OPTION;
    if (use_light)
        JO_ADD_FLAG(mesh->data.attributes[index].sort, JO_3D_USE_LIGHT);
    mesh->data.attributes[index].texture_id = sprite_id;
    // (drawn in bands of its lines when it is spread in depth, see jo_3d_set_texture_bands(): a texture with tiles keeps them)
    if (__jo_3d_tiles[sprite_id] == JO_NULL)
        jo_3d_set_texture_bands(sprite_id, true);
    if (__jo_sprite_pic[sprite_id].color_mode == JO_VDP1_TEXTURE_SIZE_SHIFT_256_COLORS)
    {
        // (without the end codes unless the texture has them: the color 255 is a color of the palette, see below)
        mesh->data.attributes[index].color = (unsigned short)__jo_sprite_attributes.color_table_index;
        mesh->data.attributes[index].draw_mode = (JO_VDP1_COLOR_MODE_256_BANK | JO_VDP1_NO_GOURAUD | jo_3d_palette_end_code_mode(sprite_id)) |
                                                 JO_VDP1_DIRECTION_DRAW_MODE(JO_VDP1_SPRITE_NO_FLIP);
        JO_ADD_FLAG(mesh->data.attributes[index].sort, JO_3D_USE_PALETTE);
    }
    else if (__jo_sprite_pic[sprite_id].color_mode == JO_VDP1_TEXTURE_SIZE_SHIFT_16_COLORS && __jo_sprite_lut[sprite_id] == 0)
    {
        // 16 colors without a table (jo_sprite_add_4bits_image()): the sub-palette of the sprites, as they are (no gouraud,
        // no light), as the 256 colors textures take the palette of the sprites
        mesh->data.attributes[index].color = (unsigned short)__jo_sprite_attributes.color_table_index;
        mesh->data.attributes[index].draw_mode = (JO_VDP1_COLOR_MODE_16_BANK | JO_VDP1_NO_GOURAUD | jo_3d_palette_end_code_mode(sprite_id)) |
                                                 JO_VDP1_DIRECTION_DRAW_MODE(JO_VDP1_SPRITE_NO_FLIP);
        JO_ADD_FLAG(mesh->data.attributes[index].sort, JO_3D_USE_PALETTE);
    }
    else if (__jo_sprite_pic[sprite_id].color_mode == JO_VDP1_TEXTURE_SIZE_SHIFT_16_COLORS)
    {
        // 16 colors and their color lookup table: RGB colors (gouraud, half transparency, light like an RGB texture). Without
        // the end codes unless the texture has them (see jo_sprite_add_end_codes()): the color 15 of the table is a color
        // (the JOM files use 15 colors), with the end codes 2 of them stopped the line, the rest of the line was not drawn
        mesh->data.attributes[index].color = __jo_sprite_lut[sprite_id];
        mesh->data.attributes[index].draw_mode = (JO_VDP1_COLOR_MODE_16_LOOKUP | JO_VDP1_NO_GOURAUD | jo_3d_palette_end_code_mode(sprite_id)) |
                                                 JO_VDP1_DIRECTION_DRAW_MODE(JO_VDP1_SPRITE_NO_FLIP);
    }
    else
    {
        mesh->data.attributes[index].color = JO_VDP1_NO_PALETTE;
        mesh->data.attributes[index].draw_mode = (JO_VDP1_COLOR_MODE_RGB | JO_VDP1_NO_GOURAUD) | JO_VDP1_DIRECTION_DRAW_MODE(JO_VDP1_SPRITE_NO_FLIP);
    }
    JO_ADD_FLAG(mesh->data.attributes[index].draw_mode, kept);
    mesh->data.attributes[index].direction = JO_VDP1_DIRECTION_COMMAND(JO_VDP1_SPRITE_NO_FLIP);
}

void                        jo_3d_set_mesh_polygon_texture_bank(jo_3d_mesh * const mesh, const int sprite_id, const jo_palette * const palette,
                                                                const int bank, const unsigned int index)
{
    jo_3d_polygon_attribute *attribute;

#ifdef JO_DEBUG
    if (palette == JO_NULL)
    {
        jo_core_error("palette is null");
        return ;
    }
#endif
    jo_3d_set_mesh_polygon_texture(mesh, sprite_id, index);
    // (the color bank mode in place of the color lookup table: the color is the first one of the bank)
    attribute = &mesh->data.attributes[index];
    attribute->draw_mode = (unsigned short)((attribute->draw_mode & ~JO_VDP1_COLOR_MODE_MASK) | JO_VDP1_COLOR_MODE_16_BANK);
    attribute->color = (unsigned short)(palette->id * 256 + bank * 16);
}

void                        jo_3d_set_mesh_fade_level(jo_3d_mesh * const mesh, const int level)
{
    const unsigned short        bits = (unsigned short)(level << JO_3D_FADE_LEVEL_SHIFT);
    jo_3d_polygon_attribute     *attribute;
    unsigned int                mode;
    unsigned int                k;

#ifdef JO_DEBUG
    if (mesh == JO_NULL)
    {
        jo_core_error("mesh is null");
        return ;
    }
#endif
    for (JO_ZERO(k), attribute = mesh->data.attributes; k < mesh->data.polygon_count; ++k, ++attribute)
    {
        mode = attribute->draw_mode & JO_VDP1_COLOR_MODE_MASK;
        if (attribute->sort & JO_3D_USE_TEXTURE ? mode == JO_VDP1_COLOR_MODE_16_LOOKUP || mode == JO_VDP1_COLOR_MODE_RGB :
            (attribute->color & JO_COLOR_SATURN_MSB) != 0)
            continue;
        attribute->color = (unsigned short)((attribute->color & ~JO_3D_FADE_LEVEL_MASK) | bits);
    }
}

void                        jo_3d_set_mesh_polygon_texture_palette(jo_3d_mesh * const mesh, const int sprite_id, const jo_palette * const palette,
                                                                   const unsigned int index)
{
#ifdef JO_DEBUG
    if (palette == JO_NULL)
    {
        jo_core_error("palette is null");
        return ;
    }
#endif
    jo_3d_set_mesh_polygon_texture(mesh, sprite_id, index);
    // (the color bank of a 256 colors texture: the first color of the palette, see jo_create_palette())
    mesh->data.attributes[index].color = (unsigned short)(palette->id * 256);
}

void                        jo_3d_set_mesh_texture(jo_3d_mesh * const mesh, const int sprite_id)
{
    unsigned int            i;

#ifdef JO_DEBUG
    if (mesh == JO_NULL)
    {
        jo_core_error("mesh is null");
        return ;
    }
    // (once: not an error for each polygon)
    if (sprite_id < 0)
    {
        jo_core_error("Wrong sprite id (%d)", sprite_id);
        return ;
    }
    if (__JO_SPRITE_IS_MISSING(sprite_id))
        return ;
#endif
    for (JO_ZERO(i); i < mesh->data.polygon_count; ++i)
        jo_3d_set_mesh_polygon_texture(mesh, sprite_id, i);
}

void                        jo_3d_set_mesh_polygon_wireframe(jo_3d_mesh * const mesh, const unsigned int index, bool wireframe)
{
    // (the color of the polygon, its light, screen doors and half transparency kept, see jo_3d_set_mesh_polygon_color_ex())
    jo_3d_set_mesh_polygon_color_ex(mesh, mesh->data.attributes[index].color, index, wireframe);
}

void                        jo_3d_set_mesh_polygon_color_ex(jo_3d_mesh * const mesh, const jo_color color, const unsigned int index, bool wireframe)
{
    bool                    use_light;
    unsigned short          kept;

#ifdef JO_DEBUG
    if (mesh == JO_NULL)
    {
        jo_core_error("mesh is null");
        return ;
    }
    if (index >= mesh->data.polygon_count)
    {
        jo_core_error("index (%d) is too high (max=%d)", (int)index, (int)mesh->data.polygon_count);
        return ;
    }
#endif
    use_light = (mesh->data.attributes[index].sort & JO_3D_USE_LIGHT) != 0;
    kept = jo_3d_kept_draw_mode(&mesh->data.attributes[index], false);
    mesh->data.attributes[index].sort = jo_3d_kept_sort(&mesh->data.attributes[index]) |
                                        JO_VDP1_DIRECTION_OPTIONS(wireframe ? JO_VDP1_POLYLINE : JO_VDP1_POLYGON) | JO_3D_NO_OPTION;
    if (use_light)
        JO_ADD_FLAG(mesh->data.attributes[index].sort, JO_3D_USE_LIGHT);
    mesh->data.attributes[index].texture_id = JO_3D_NO_TEXTURE;
    mesh->data.attributes[index].draw_mode = (JO_VDP1_COLOR_MODE_RGB | JO_VDP1_NO_GOURAUD) | JO_VDP1_DIRECTION_DRAW_MODE(wireframe ? JO_VDP1_POLYLINE : JO_VDP1_POLYGON);
    JO_ADD_FLAG(mesh->data.attributes[index].draw_mode, kept);
    mesh->data.attributes[index].color = color;
    mesh->data.attributes[index].direction = JO_VDP1_DIRECTION_COMMAND(wireframe ? JO_VDP1_POLYLINE : JO_VDP1_POLYGON);
}

void                        jo_3d_set_mesh_color(jo_3d_mesh * const mesh, const jo_color color)
{
    jo_3d_set_mesh_color_ex(mesh, color, false);
}

void                        jo_3d_set_mesh_color_ex(jo_3d_mesh * const mesh, const jo_color color, bool wireframe)
{
    unsigned int            i;

#ifdef JO_DEBUG
    if (mesh == JO_NULL)
    {
        jo_core_error("mesh is null");
        return ;
    }
#endif
    for (JO_ZERO(i); i < mesh->data.polygon_count; ++i)
        jo_3d_set_mesh_polygon_color_ex(mesh, color, i, wireframe);
}

/** @brief Free the table of the quads of the sprites when it has none (see jo_3d_create_sprite_quad()) */
static void         jo_3d_sprite_quad_table_release(void)
{
    if (__jo_sprite_quad == JO_NULL || __jo_sprite_quad_count != 0)
        return ;
    jo_free(__jo_sprite_quad);
    __jo_sprite_quad = JO_NULL;
}

void                jo_3d_free_sprite_quad(int sprite_id)
{
#ifdef JO_DEBUG
    if (sprite_id < 0 || sprite_id >= JO_MAX_SPRITE)
    {
        jo_core_error("Invalid sprite_id (%d)", sprite_id);
        return ;
    }
    if (__jo_sprite_quad == JO_NULL || __jo_sprite_quad[sprite_id] == JO_NULL)
    {
        jo_core_error("No sprite quad for sprite_id %d", sprite_id);
        return ;
    }
#endif
    if (__jo_sprite_quad == JO_NULL || __jo_sprite_quad[sprite_id] == JO_NULL)
        return ;
    jo_free(__jo_sprite_quad[sprite_id]->data.points);
    jo_free(__jo_sprite_quad[sprite_id]);
    __jo_sprite_quad[sprite_id] = JO_NULL;
    // (the table with the last quad: allocated before it, freed after it)
    --__jo_sprite_quad_count;
    jo_3d_sprite_quad_table_release();
}

bool                jo_3d_create_sprite_quad(const int sprite_id)
{
    jo_3d_quad      *quad;
    int             img_width;
    int             img_height;
    jo_vertice      *vertices;

    // (created already: kept, a second quad lost the first one)
    if (sprite_id < 0 || sprite_id >= JO_MAX_SPRITE)
        return (false);
#ifdef JO_DEBUG
    if (__JO_SPRITE_IS_MISSING(sprite_id))
        return (false);
#endif
    if (__jo_sprite_quad != JO_NULL && __jo_sprite_quad[sprite_id] != JO_NULL)
        return (true);
    // The table of the quads with the first one
    if (__jo_sprite_quad == JO_NULL)
    {
        if ((__jo_sprite_quad = (jo_3d_quad **)jo_malloc_with_behaviour(JO_MAX_SPRITE * sizeof(*__jo_sprite_quad), JO_FAST_ALLOCATION)) == JO_NULL)
        {
#ifdef JO_DEBUG
            jo_core_error("Out of memory #0");
#endif
            return (false);
        }
        jo_memset(__jo_sprite_quad, 0, JO_MAX_SPRITE * sizeof(*__jo_sprite_quad));
    }
    if ((quad = (jo_3d_quad *)jo_malloc_with_behaviour(sizeof(*quad), JO_FAST_ALLOCATION)) == JO_NULL)
    {
        jo_3d_sprite_quad_table_release();
#ifdef JO_DEBUG
        jo_core_error("Out of memory #1");
#endif
        return (false);
    }
    if ((vertices = (jo_vertice *)jo_malloc_with_behaviour(4 * sizeof(*vertices), JO_FAST_ALLOCATION)) == JO_NULL)
    {
        jo_free(quad);
        jo_3d_sprite_quad_table_release();
#ifdef JO_DEBUG
        jo_core_error("Out of memory #2");
#endif
        return (false);
    }
    __jo_sprite_quad[sprite_id] = quad;
    ++__jo_sprite_quad_count;
    jo_3d_create_plane(__jo_sprite_quad[sprite_id], vertices);
    img_width = JO_DIV_BY_2(jo_sprite_get_width(sprite_id));
    img_height = JO_DIV_BY_2(jo_sprite_get_height(sprite_id));
    vertices[0].x = JO_MULT_BY_65536(-img_width);
    vertices[1].x = JO_MULT_BY_65536(img_width);
    vertices[2].x = JO_MULT_BY_65536(img_width);
    vertices[3].x = JO_MULT_BY_65536(-img_width);
    vertices[0].y = JO_MULT_BY_65536(-img_height);
    vertices[1].y = JO_MULT_BY_65536(-img_height);
    vertices[2].y = JO_MULT_BY_65536(img_height);
    vertices[3].y = JO_MULT_BY_65536(img_height);
    JO_ZERO(vertices[0].z);
    JO_ZERO(vertices[1].z);
    JO_ZERO(vertices[2].z);
    JO_ZERO(vertices[3].z);
    jo_3d_set_texture(__jo_sprite_quad[sprite_id], sprite_id);
    jo_3d_set_screen_doors(__jo_sprite_quad[sprite_id], false);
    jo_3d_set_light(__jo_sprite_quad[sprite_id], false);
    return (true);
}

/** @brief The bounds of the points of a mesh (whole units)
 *  @param lo x, y, z min (output)
 *  @param hi x, y, z max (output)
 *  @return false if the mesh has no point
 */
static bool                                 jo_3d_mesh_get_whole_bounds(const jo_3d_mesh * const mesh, int * const lo, int * const hi)
{
    const jo_fixed                          *v;
    unsigned int                            j;
    int                                     k;

    if (mesh->data.point_count == 0)
        return (false);
    for (k = 0; k < 3; ++k)
    {
        lo[k] = 0x7fffffff;
        hi[k] = -0x7fffffff;
    }
    for (j = 0; j < mesh->data.point_count; ++j)
    {
        v = (const jo_fixed *)&mesh->data.points[j];
        for (k = 0; k < 3; ++k)
        {
            lo[k] = JO_MIN(lo[k], jo_fixed2int(v[k]));
            hi[k] = JO_MAX(hi[k], jo_fixed2int(v[k]));
        }
    }
    return (true);
}

int                                         jo_3d_mesh_get_bounding_sphere(const jo_3d_mesh * const mesh, jo_pos3D_fixed * const center)
{
    int                                     lo[3];
    int                                     hi[3];

    if (!jo_3d_mesh_get_whole_bounds(mesh, lo, hi))
    {
        center->x = 0;
        center->y = 0;
        center->z = 0;
        return (0);
    }
    center->x = jo_int2fixed((lo[0] + hi[0]) / 2);
    center->y = jo_int2fixed((lo[1] + hi[1]) / 2);
    center->z = jo_int2fixed((lo[2] + hi[2]) / 2);
    // (the half sizes: 3 x 32767^2 fits in 32 bits, the whole sizes overflowed for the meshes bigger than about 37000)
    // (unsigned: the sum of the 3 squares goes over 2^31)
    return (jo_sqrt((unsigned int)JO_SQUARE((hi[0] - lo[0] + 1) / 2) + (unsigned int)JO_SQUARE((hi[1] - lo[1] + 1) / 2) +
                    (unsigned int)JO_SQUARE((hi[2] - lo[2] + 1) / 2)) + 2);
}

void                                        jo_3d_mesh_get_bounding_box(const jo_3d_mesh * const mesh, jo_pos3D_fixed * const center,
                                                                        jo_pos3D_fixed * const half_size)
{
    int                                     lo[3];
    int                                     hi[3];
    jo_fixed                                *c;
    jo_fixed                                *h;
    int                                     k;

    c = (jo_fixed *)center;
    h = (jo_fixed *)half_size;
    if (!jo_3d_mesh_get_whole_bounds(mesh, lo, hi))
    {
        for (k = 0; k < 3; ++k)
        {
            c[k] = 0;
            h[k] = 0;
        }
        return;
    }
    // (the points are rounded down to whole units: one more on each side)
    for (k = 0; k < 3; ++k)
    {
        c[k] = (jo_int2fixed(lo[k]) >> 1) + (jo_int2fixed(hi[k]) >> 1);
        h[k] = (jo_fixed)JO_MIN((unsigned int)(hi[k] - lo[k]) * JO_FIXED_1_DIV_2 + JO_FIXED_1, (unsigned int)JO_FIXED_MAX);
    }
}

/** @brief The box of a ray segment (whole units, a margin of 1)
 *  @param o Origin
 *  @param d Direction (unit vector)
 *  @param length Length (Q16.16)
 *  @param box x, y, z min, then max
 */
static  __jo_force_inline void              jo_3d_ray_segment_box(const jo_pos3D_fixed * const o, const jo_pos3D_fixed * const d,
                                                                  const jo_fixed length, int * const box)
{
    int                                     e[3];

    // (the end in whole units, 64 bits: a long ray (the length of a ray without limit, JO_FIXED_MAX) went over 32767 units
    // and wrapped, the box was on the other side of the origin and the polygons in front of it were not hit. Once per hit)
    e[0] = (int)((((long long)o->x << 16) + (long long)d->x * length) >> 32);
    e[1] = (int)((((long long)o->y << 16) + (long long)d->y * length) >> 32);
    e[2] = (int)((((long long)o->z << 16) + (long long)d->z * length) >> 32);
    box[0] = JO_MIN(jo_fixed2int(o->x), e[0]) - 1;
    box[1] = JO_MIN(jo_fixed2int(o->y), e[1]) - 1;
    box[2] = JO_MIN(jo_fixed2int(o->z), e[2]) - 1;
    box[3] = JO_MAX(jo_fixed2int(o->x), e[0]) + 1;
    box[4] = JO_MAX(jo_fixed2int(o->y), e[1]) + 1;
    box[5] = JO_MAX(jo_fixed2int(o->z), e[2]) + 1;
}

/** @brief Polygons per group of the planes for the rays (a box for each group, see jo_3d_mesh_create_ray_planes()), a
 *  power of 2 */
# define JO_3D_RAY_PLANE_GROUP              (8)
# define JO_3D_RAY_PLANE_GROUPS(COUNT)      (((COUNT) + JO_3D_RAY_PLANE_GROUP - 1) / JO_3D_RAY_PLANE_GROUP)
/** @brief The box of a group (whole units: x, y, z min, then max), after the planes of the polygons */
typedef struct
{
    short                                   box[6];
}                                           jo_3d_ray_group;
# define JO_3D_RAY_GROUPS(PLANES, COUNT)    ((const jo_3d_ray_group *)((PLANES) + (COUNT)))
/** @brief Polygons per big group (a box for each, after the boxes of the groups): a long ray across a room skips most of a
 *  big mesh with them (the loop on the groups of 8 polygons cost about 0.1 ms for a mesh of 3000 polygons) */
# define JO_3D_RAY_PLANE_BIG_GROUP          (64)
# define JO_3D_RAY_PLANE_BIG_GROUPS(COUNT)  (((COUNT) + JO_3D_RAY_PLANE_BIG_GROUP - 1) / JO_3D_RAY_PLANE_BIG_GROUP)
# define JO_3D_RAY_BIG_GROUPS(PLANES, COUNT) (JO_3D_RAY_GROUPS(PLANES, COUNT) + JO_3D_RAY_PLANE_GROUPS(COUNT))

/** @brief What a box must meet to be tested by a ray (see jo_3d_ray_next_polygon()): the box of the segment, the line seen
 *  from above (its normal Q12, its offset, the byte offsets of the corners of a box farthest on each side of it) */
typedef struct
{
    int                                     segment[6];
    int                                     lx;
    int                                     lz;
    int                                     line_o;
    int                                     hi_x;
    int                                     hi_z;
    int                                     lo_x;
    int                                     lo_z;
}                                           jo_3d_ray_filter;

/** @brief A box (whole units: x, y, z min, then max) can't hold a hit of the ray: out of the box of the segment, or all on one
 *  side of the line of the ray seen from above, farther than 8 units (the point of a hit is a few units at most from the line) */
static  __jo_force_inline bool              jo_3d_ray_box_out(const short * const box, const jo_3d_ray_filter * const f)
{
    return (f->segment[3] < box[0] || f->segment[4] < box[1] || f->segment[5] < box[2] ||
            f->segment[0] > box[3] || f->segment[1] > box[4] || f->segment[2] > box[5] ||
            f->lx * *(const short *)((const char *)box + f->hi_x) + f->lz * *(const short *)((const char *)box + f->hi_z) - f->line_o < -8 * 4096 ||
            f->lx * *(const short *)((const char *)box + f->lo_x) + f->lz * *(const short *)((const char *)box + f->lo_z) - f->line_o > 8 * 4096);
}

/** @brief The next polygon whose box can hold a hit of the ray (the boxes of the big groups, of the groups, then of the
 *  polygons: the most polygons stop here. A small function: its values stay in the registers)
 *  @param planes The planes of the polygons of the mesh (then the boxes of the groups and of the big groups)
 *  @param k First polygon
 *  @param count Polygons of the mesh
 *  @param f Filter
 *  @return The polygon, count: none
 */
static unsigned int __attribute__((noinline)) jo_3d_ray_next_polygon(const jo_3d_ray_plane * const planes, unsigned int k,
                                                                    const unsigned int count, const jo_3d_ray_filter * const f)
{
    const jo_3d_ray_group                   *groups;
    const jo_3d_ray_group                   *big;
    const jo_3d_ray_plane                   *q;
    const jo_3d_ray_plane                   *q_end;
    unsigned int                            end;

    groups = JO_3D_RAY_GROUPS(planes, count);
    big = JO_3D_RAY_BIG_GROUPS(planes, count);
    while (k < count)
    {
        if ((k & (JO_3D_RAY_PLANE_BIG_GROUP - 1)) == 0 && jo_3d_ray_box_out(big[k / JO_3D_RAY_PLANE_BIG_GROUP].box, f))
        {
            k += JO_3D_RAY_PLANE_BIG_GROUP;
            continue;
        }
        // (the polygons of a group are near each other: the order of the model)
        if ((k & (JO_3D_RAY_PLANE_GROUP - 1)) == 0 && jo_3d_ray_box_out(groups[k / JO_3D_RAY_PLANE_GROUP].box, f))
        {
            k += JO_3D_RAY_PLANE_GROUP;
            continue;
        }
        // The polygons to the end of the group (a pointer, not an index: the loop stays in the registers)
        end = JO_MIN((k | (JO_3D_RAY_PLANE_GROUP - 1)) + 1, count);
        for (q = planes + k, q_end = planes + end; q < q_end; ++q)
            if (!jo_3d_ray_box_out(q->box, f))
                return ((unsigned int)(q - planes));
        k = end;
    }
    return (count);
}

/** @brief First polygon of a mesh hit by a ray (see jo_3d_mesh_ray_hit()), with the planes of its polygons or without them
 *  @param planes The planes of the polygons (see jo_3d_mesh_create_ray_planes()), used if with_planes */
static  __jo_force_inline bool              jo_3d_mesh_ray_hit_in(const jo_3d_mesh * const mesh, const jo_3d_ray_plane * const planes,
                                                                  const bool with_planes, const bool with_line, const jo_pos3D_fixed * const o,
                                                                  const jo_pos3D_fixed * const d, jo_fixed * const best,
                                                                  jo_pos3D_fixed * const normal)
{
    const jo_3d_polygon                     *p;
    const jo_pos3D_fixed                    *points;
    const jo_pos3D_fixed                    *a;
    const jo_pos3D_fixed                    *b;
    int                                     ox;
    int                                     oy;
    int                                     oz;
    int                                     dx;
    int                                     dy;
    int                                     dz;
    int                                     nx;
    int                                     ny;
    int                                     nz;
    int                                     qx;
    int                                     qy;
    int                                     qz;
    int                                     ex;
    int                                     ey;
    int                                     ez;
    int                                     wx;
    int                                     wy;
    int                                     wz;
    int                                     den;
    int                                     num;
    int                                     side;
    int                                     limit;
    jo_fixed                                t;
    unsigned int                            k;
    int                                     j;
    int                                     sign;
    bool                                    hit;
    jo_3d_ray_filter                        f;
    unsigned int                            count;

    hit = false;
    points = mesh->data.points;
    ox = jo_fixed2int(o->x);
    oy = jo_fixed2int(o->y);
    oz = jo_fixed2int(o->z);
    dx = d->x >> 2;
    dy = d->y >> 2;
    dz = d->z >> 2;
    // (with the planes: the box of the segment, smaller at each hit, see jo_3d_ray_segment_box())
    if (with_planes)
        jo_3d_ray_segment_box(o, d, *best, f.segment);
    // (with the planes: the line of the ray seen from above, its normal (lx, lz) Q12: a box all on one side of it, farther
    // than 8 units, is skipped (a long ray across a room: its box meets most groups). The point of a hit is a few units at
    // most from the line (rounded): the same result. The corners of a box farthest on each side (byte offsets). Without
    // the line: a normal 0, every box meets it)
    if (with_line)
    {
        f.lx = -(d->z >> 4);
        f.lz = d->x >> 4;
    }
    else
    {
        JO_ZERO(f.lx);
        JO_ZERO(f.lz);
    }
    f.line_o = f.lx * ox + f.lz * oz;
    f.hi_x = f.lx > 0 ? 3 * 2 : 0;
    f.hi_z = f.lz > 0 ? 5 * 2 : 2 * 2;
    f.lo_x = 3 * 2 - f.hi_x;
    f.lo_z = 7 * 2 - f.hi_z;
    count = mesh->data.polygon_count;
    for (k = 0, p = mesh->data.polygons; k < count; ++k, ++p)
    {
        // (with the planes: the boxes of the big groups, of the groups and of the polygons that don't meet the segment, see
        // jo_3d_ray_next_polygon(). The same result: the boxes of the polygons are in the boxes of their groups)
        if (with_planes)
        {
            k = jo_3d_ray_next_polygon(planes, k, count, &f);
            if (k >= count)
                break;
            p = mesh->data.polygons + k;
        }
        // Plane of the polygon: t = n.(a - o) / n.d. Normal and direction Q14. Only the front faces (the walls have a
        // polygon on each side: the inside and the outside)
        if (with_planes)
        {
            nx = planes[k].nx;
            ny = planes[k].ny;
            nz = planes[k].nz;
        }
        else
        {
            nx = p->normal.x >> 2;
            ny = p->normal.y >> 2;
            nz = p->normal.z >> 2;
        }
        // ((sum >> 14) > -16, without the shift: a shift of 14 bits is a call on the SH-2, most polygons stop here)
        den = nx * dx + ny * dy + nz * dz;
        if (den >= -16 * 16384)
            continue;
        // (den < 0: its arithmetic shift is the complement of the logical shift of its complement, without the call of the
        // library of the compiler for a shift of 14 bits)
        den = (int)~((unsigned int)~den >> 14);
        // (with the planes: n.a - n.o, the same 32 bits result)
        if (with_planes)
            num = planes[k].d - (nx * ox + ny * oy + nz * oz);
        else
        {
            a = &points[p->vertices[0]];
            num = nx * (jo_fixed2int(a->x) - ox) + ny * (jo_fixed2int(a->y) - oy) + nz * (jo_fixed2int(a->z) - oz);
        }
        // 0 < t < best (world units: num / den), the division only for the polygons in front
        if ((num > 0) != (den > 0) || num == 0)
            continue;
        // (the whole units of best, plus one: a quick test before the division; then t < best exactly. With the whole
        // units only, a polygon less than 1 unit in front of the hit found before was not taken: the hit depended on the
        // order of the polygons)
        limit = (jo_fixed2int(*best) + 1) * (den > 0 ? den : -den);
        if ((num > 0 ? num : -num) >= limit)
            continue;
        t = jo_fixed_div(num, den);
        if (t >= *best)
            continue;
        qx = ox + jo_fixed2int(jo_fixed_mult(d->x, t));
        qy = oy + jo_fixed2int(jo_fixed_mult(d->y, t));
        qz = oz + jo_fixed2int(jo_fixed_mult(d->z, t));
        // (with the planes: out of the box of the polygon, out of the polygon. Most polygons of a wall are in the same plane)
        if (with_planes && (qx < planes[k].box[0] || qy < planes[k].box[1] || qz < planes[k].box[2] || qx > planes[k].box[3] ||
                            qy > planes[k].box[4] || qz > planes[k].box[5]))
            continue;
        // Inside of the quad (convex): the point is on the same side of the 4 edges (an edge of length 0 for a triangle).
        // (e x w).n: e x w / 16 (edges of 4000 units at most), normal Q8
        // (the normal Q8: nx >> 6 without the call of libgcc (___ashiftrt_r4_6): the logical shift of nx + 2^31, minus
        // 2^25, the same value)
        nx = (int)(((unsigned int)nx + 0x80000000u) >> 6) - (1 << 25);
        ny = (int)(((unsigned int)ny + 0x80000000u) >> 6) - (1 << 25);
        nz = (int)(((unsigned int)nz + 0x80000000u) >> 6) - (1 << 25);
        sign = 0;
        for (j = 0; j < 4; ++j)
        {
            a = &points[p->vertices[j]];
            b = &points[p->vertices[(j + 1) & 3]];
            ex = jo_fixed2int(b->x - a->x);
            ey = jo_fixed2int(b->y - a->y);
            ez = jo_fixed2int(b->z - a->z);
            wx = qx - jo_fixed2int(a->x);
            wy = qy - jo_fixed2int(a->y);
            wz = qz - jo_fixed2int(a->z);
            side = ((ey * wz - ez * wy) >> 4) * nx + ((ez * wx - ex * wz) >> 4) * ny + ((ex * wy - ey * wx) >> 4) * nz;
            if (side == 0)
                continue;
            if (sign == 0)
                sign = side > 0 ? 1 : -1;
            else if ((side > 0 ? 1 : -1) != sign)
                break;
        }
        if (j < 4)
            continue;
        *best = t;
        *normal = p->normal;
        hit = true;
        if (with_planes)
            jo_3d_ray_segment_box(o, d, t, f.segment);
    }
    return (hit);
}

/** @brief A fraction of a ray out of its length (a face of the box that the ray doesn't reach) */
#define JO_3D_RAY_BOX_FAR                   (2 * JO_FIXED_1)

/** @brief Where a ray crosses a face of a box (fraction of its length, Q16.16) */
static __jo_force_inline jo_fixed           jo_3d_ray_box_cross(const jo_fixed to_face, const jo_fixed delta)
{
    if (JO_ABS(to_face) < JO_ABS(delta))
        return (jo_fixed_div(to_face, delta));
    return ((to_face ^ delta) < 0 ? -JO_3D_RAY_BOX_FAR : JO_3D_RAY_BOX_FAR);
}

/** @brief Keep the part [t0, t1] of a ray (fractions of its length) between the 2 faces of a box on an axis: false if none */
static bool                                 jo_3d_ray_box_axis(const jo_fixed start, const jo_fixed delta, const jo_fixed lo, const jo_fixed hi,
                                                               jo_fixed * const t0, jo_fixed * const t1)
{
    const jo_fixed                          end = start + delta;
    jo_fixed                                a;
    jo_fixed                                b;

    if (start > lo && start < hi && end > lo && end < hi)
        return (true);
    if ((start <= lo && end <= lo) || (start >= hi && end >= hi))
        return (false);
    a = jo_3d_ray_box_cross(lo - start, delta);
    b = jo_3d_ray_box_cross(hi - start, delta);
    *t0 = JO_MAX(*t0, JO_MIN(a, b));
    *t1 = JO_MIN(*t1, JO_MAX(a, b));
    return (*t0 < *t1);
}

bool                                        jo_3d_ray_box_hit(const jo_pos3D_fixed * const origin, const jo_pos3D_fixed * const dir,
                                                              const jo_fixed max_t, const jo_pos3D_fixed * const center,
                                                              const jo_pos3D_fixed * const half_size)
{
    jo_fixed                                t0;
    jo_fixed                                t1;

    t0 = 0;
    t1 = JO_FIXED_1;
    return (jo_3d_ray_box_axis(origin->x, jo_fixed_mult(dir->x, max_t), center->x - half_size->x, center->x + half_size->x, &t0, &t1) &&
            jo_3d_ray_box_axis(origin->z, jo_fixed_mult(dir->z, max_t), center->z - half_size->z, center->z + half_size->z, &t0, &t1) &&
            jo_3d_ray_box_axis(origin->y, jo_fixed_mult(dir->y, max_t), center->y - half_size->y, center->y + half_size->y, &t0, &t1));
}

bool                                        jo_3d_push_out_of_box(jo_pos3D_fixed * const position, const jo_pos3D_fixed * const center,
                                                                  const jo_pos3D_fixed * const half_size)
{
    const jo_fixed                          dx = position->x - center->x;
    const jo_fixed                          dz = position->z - center->z;

    if (JO_ABS(dx) >= half_size->x || JO_ABS(dz) >= half_size->z || JO_ABS(position->y - center->y) >= half_size->y)
        return (false);
    if (half_size->x - JO_ABS(dx) < half_size->z - JO_ABS(dz))
        position->x = center->x + (dx < 0 ? -half_size->x : half_size->x);
    else
        position->z = center->z + (dz < 0 ? -half_size->z : half_size->z);
    return (true);
}

/** @brief Fine steps of an angle of a free camera (a slow turn stays smooth) */
#define JO_3D_FREE_CAMERA_ANGLE_SCALE       (256)
/** @brief A speed of a free camera goes to the one asked by this share of the difference at each tick */
#define JO_3D_FREE_CAMERA_EASE              (8)
/** @brief A late frame moves a free camera further, up to this many ticks */
#define JO_3D_FREE_CAMERA_MAX_TICKS         (6)
/** @brief How far in front of a free camera its target is (world units) */
#define JO_3D_FREE_CAMERA_LOOK_DISTANCE     (64)

void                                        jo_3d_free_camera_init(jo_3d_free_camera * const cam, const jo_fixed walk_speed)
{
    jo_memset(cam, 0, sizeof(*cam));
    cam->walk_speed = walk_speed;
    cam->turn_speed = JO_3D_FREE_CAMERA_TURN_SPEED;
    cam->look_speed = JO_3D_FREE_CAMERA_LOOK_SPEED;
    cam->pitch_max = JO_3D_FREE_CAMERA_PITCH_MAX;
}

void                                        jo_3d_free_camera_set_angles(jo_3d_free_camera * const cam, const jo_angle yaw, const jo_angle pitch)
{
    cam->yaw = yaw;
    cam->pitch = pitch;
    cam->yaw_steps = (unsigned int)yaw * JO_3D_FREE_CAMERA_ANGLE_SCALE;
    cam->pitch_steps = (int)(short)pitch * JO_3D_FREE_CAMERA_ANGLE_SCALE;
    cam->forward = 0;
    cam->aside = 0;
    cam->turn = 0;
    cam->look = 0;
}

/** @brief A speed of a free camera brought nearer to the one asked */
static __jo_force_inline int                jo_3d_free_camera_ease(const int speed, const int asked)
{
    const int                               step = (asked - speed) / JO_3D_FREE_CAMERA_EASE;

    return (step == 0 ? asked : speed + step);
}

bool                                        jo_3d_free_camera_move(jo_3d_free_camera * const cam, const int forward, const int aside,
                                                                   const int turn, const int look)
{
    const jo_fixed                          asked_forward = cam->walk_speed / JO_3D_FREE_CAMERA_FULL * forward;
    const jo_fixed                          asked_aside = cam->walk_speed / JO_3D_FREE_CAMERA_FULL * aside;
    const int                               asked_turn = (int)cam->turn_speed * turn;
    const int                               asked_look = (int)cam->look_speed * look;
    const int                               pitch_max = (int)cam->pitch_max * JO_3D_FREE_CAMERA_ANGLE_SCALE;
    jo_fixed                                sine;
    jo_fixed                                cosine;
    int                                     ticks;

    for (ticks = JO_CLAMP(jo_core_get_frame_ticks(), 1, JO_3D_FREE_CAMERA_MAX_TICKS); ticks > 0; --ticks)
    {
        cam->forward = jo_3d_free_camera_ease(cam->forward, asked_forward);
        cam->aside = jo_3d_free_camera_ease(cam->aside, asked_aside);
        cam->turn = jo_3d_free_camera_ease(cam->turn, asked_turn);
        cam->look = jo_3d_free_camera_ease(cam->look, asked_look);
        cam->yaw_steps += (unsigned int)cam->turn;
        cam->pitch_steps = JO_CLAMP(cam->pitch_steps + cam->look, -pitch_max, pitch_max);
        cam->yaw = (jo_angle)(cam->yaw_steps / JO_3D_FREE_CAMERA_ANGLE_SCALE);
        sine = jo_sin_angle(cam->yaw);
        cosine = jo_cos_angle(cam->yaw);
        cam->position.x += jo_fixed_mult(sine, cam->forward) + jo_fixed_mult(cosine, cam->aside);
        cam->position.z += jo_fixed_mult(cosine, cam->forward) - jo_fixed_mult(sine, cam->aside);
    }
    cam->pitch = (jo_angle)(cam->pitch_steps / JO_3D_FREE_CAMERA_ANGLE_SCALE);
    return (forward != 0 || aside != 0 || turn != 0 || look != 0);
}

bool                                        jo_3d_free_camera_move_with_pad(jo_3d_free_camera * const cam, const int port)
{
    return (jo_3d_free_camera_move(cam, jo_input_keys_axis(port, JO_KEY_UP, JO_KEY_DOWN), jo_input_keys_axis(port, JO_KEY_R, JO_KEY_L),
                                   jo_input_keys_axis(port, JO_KEY_RIGHT, JO_KEY_LEFT), jo_input_keys_axis(port, JO_KEY_X, JO_KEY_Y)));
}

void                                        jo_3d_free_camera_look_at(const jo_3d_free_camera * const cam)
{
    const jo_fixed                          flat = jo_cos_angle(cam->pitch) * JO_3D_FREE_CAMERA_LOOK_DISTANCE;
    jo_fixed                                target[3];

    target[0] = cam->position.x + jo_fixed_mult(jo_sin_angle(cam->yaw), flat);
    target[1] = cam->position.y - jo_sin_angle(cam->pitch) * JO_3D_FREE_CAMERA_LOOK_DISTANCE;
    target[2] = cam->position.z + jo_fixed_mult(jo_cos_angle(cam->yaw), flat);
    __jo_3d_look_at(&cam->position.x, target, 0);
}

/** @brief Fine steps of the angle of an orbit camera (a slow turn stays smooth) */
#define JO_3D_ORBIT_CAMERA_ANGLE_SCALE      (256)
/** @brief A speed of an orbit camera goes to the one asked by this share of the difference at each tick */
#define JO_3D_ORBIT_CAMERA_EASE             (8)
/** @brief A late frame moves an orbit camera further, up to this many ticks */
#define JO_3D_ORBIT_CAMERA_MAX_TICKS        (6)
/** @brief The limits of an orbit camera from its first distance, its speeds from it */
#define JO_3D_ORBIT_CAMERA_REACH            (4)
#define JO_3D_ORBIT_CAMERA_SPEED_DIVIDER    (128)

void                                        jo_3d_orbit_camera_init(jo_3d_orbit_camera * const cam, const jo_fixed distance, const jo_fixed height)
{
    jo_memset(cam, 0, sizeof(*cam));
    cam->distance = distance;
    cam->height = height;
    cam->distance_min = distance / JO_3D_ORBIT_CAMERA_REACH;
    cam->distance_max = distance * JO_3D_ORBIT_CAMERA_REACH;
    cam->height_min = -cam->distance_max;
    cam->height_max = cam->distance_max;
    cam->turn_speed = JO_3D_ORBIT_CAMERA_TURN_SPEED;
    cam->zoom_speed = distance / JO_3D_ORBIT_CAMERA_SPEED_DIVIDER;
    cam->rise_speed = cam->zoom_speed;
}

/** @brief A speed of an orbit camera brought nearer to the one asked */
static __jo_force_inline int                jo_3d_orbit_camera_ease(const int speed, const int asked)
{
    const int                               step = (asked - speed) / JO_3D_ORBIT_CAMERA_EASE;

    return (step == 0 ? asked : speed + step);
}

bool                                        jo_3d_orbit_camera_move(jo_3d_orbit_camera * const cam, const int turn, const int zoom, const int rise)
{
    const int                               asked_turn = (int)cam->turn_speed * turn;
    const jo_fixed                          asked_zoom = cam->zoom_speed / JO_3D_ORBIT_CAMERA_FULL * zoom;
    const jo_fixed                          asked_rise = cam->rise_speed / JO_3D_ORBIT_CAMERA_FULL * rise;
    unsigned int                            steps;
    int                                     ticks;

    steps = (unsigned int)cam->yaw * JO_3D_ORBIT_CAMERA_ANGLE_SCALE + cam->yaw_fraction;
    for (ticks = JO_CLAMP(jo_core_get_frame_ticks(), 1, JO_3D_ORBIT_CAMERA_MAX_TICKS); ticks > 0; --ticks)
    {
        cam->turn = jo_3d_orbit_camera_ease(cam->turn, asked_turn);
        cam->zoom = jo_3d_orbit_camera_ease(cam->zoom, asked_zoom);
        cam->rise = jo_3d_orbit_camera_ease(cam->rise, asked_rise);
        // (to its right around its target: it looks more to its left)
        steps -= (unsigned int)cam->turn;
        cam->distance = JO_CLAMP(cam->distance - cam->zoom, cam->distance_min, cam->distance_max);
        cam->height = JO_CLAMP(cam->height + cam->rise, cam->height_min, cam->height_max);
    }
    cam->yaw = (jo_angle)(steps / JO_3D_ORBIT_CAMERA_ANGLE_SCALE);
    cam->yaw_fraction = steps % JO_3D_ORBIT_CAMERA_ANGLE_SCALE;
    return (turn != 0 || zoom != 0 || rise != 0);
}

bool                                        jo_3d_orbit_camera_move_with_pad(jo_3d_orbit_camera * const cam, const int port)
{
    return (jo_3d_orbit_camera_move(cam, jo_input_keys_axis(port, JO_KEY_RIGHT, JO_KEY_LEFT), jo_input_keys_axis(port, JO_KEY_UP, JO_KEY_DOWN),
                                    jo_input_keys_axis(port, JO_KEY_R, JO_KEY_L)));
}

void                                        jo_3d_orbit_camera_get_position(const jo_3d_orbit_camera * const cam, jo_pos3D_fixed * const position)
{
    position->x = cam->target.x - jo_fixed_mult(jo_sin_angle(cam->yaw), cam->distance);
    position->y = cam->target.y - cam->height;
    position->z = cam->target.z - jo_fixed_mult(jo_cos_angle(cam->yaw), cam->distance);
}

void                                        jo_3d_orbit_camera_get_axes(const jo_3d_orbit_camera * const cam, jo_vector_fixed * const right,
                                                                        jo_vector_fixed * const down, jo_vector_fixed * const forward)
{
    jo_fixed                                sin_yaw;
    jo_fixed                                cos_yaw;
    jo_fixed                                sin_pitch;
    jo_fixed                                cos_pitch;

    jo_sincos_angle(cam->yaw, &sin_yaw, &cos_yaw);
    jo_sincos_angle(jo_atan2_fixed(cam->height, cam->distance), &sin_pitch, &cos_pitch);
    right->x = cos_yaw;
    JO_ZERO(right->y);
    right->z = -sin_yaw;
    down->x = -jo_fixed_mult(sin_yaw, sin_pitch);
    down->y = cos_pitch;
    down->z = -jo_fixed_mult(cos_yaw, sin_pitch);
    forward->x = jo_fixed_mult(sin_yaw, cos_pitch);
    forward->y = sin_pitch;
    forward->z = jo_fixed_mult(cos_yaw, cos_pitch);
}

void                                        jo_3d_orbit_camera_look_at(const jo_3d_orbit_camera * const cam)
{
    jo_pos3D_fixed                          position;

    jo_3d_orbit_camera_get_position(cam, &position);
    __jo_3d_look_at(&position.x, &cam->target.x, 0);
}

bool                                        jo_3d_mesh_ray_hit(const jo_3d_mesh * const mesh, const jo_pos3D_fixed * const o, const jo_pos3D_fixed * const d,
                                                               jo_fixed * const best, jo_pos3D_fixed * const normal)
{
    return (jo_3d_mesh_ray_hit_in(mesh, JO_NULL, false, false, o, d, best, normal));
}

#ifdef JO_TEST_RAY_COMPARE
int                                         __jo_test_ray_count = 0;
int                                         __jo_test_ray_mismatch = 0;
#endif

bool                                        jo_3d_mesh_ray_hit_with_planes(const jo_3d_mesh * const mesh, const jo_3d_ray_plane * const planes,
                                                                           const jo_pos3D_fixed * const o, const jo_pos3D_fixed * const d,
                                                                           jo_fixed * const best, jo_pos3D_fixed * const normal)
{
    if (planes == JO_NULL)
        return (jo_3d_mesh_ray_hit_in(mesh, JO_NULL, false, false, o, d, best, normal));
#ifdef JO_TEST_RAY_COMPARE
    // Test (not for release): the same result without the test of the line of the ray (see jo_3d_mesh_ray_hit_in())
    {
        jo_fixed                            best2;
        jo_pos3D_fixed                      normal2;
        bool                                hit2;
        bool                                hit;

        best2 = *best;
        normal2 = *normal;
        hit2 = jo_3d_mesh_ray_hit_in(mesh, planes, true, false, o, d, &best2, &normal2);
        hit = jo_3d_mesh_ray_hit_in(mesh, planes, true, true, o, d, best, normal);
        ++__jo_test_ray_count;
        if (hit != hit2 || *best != best2 || normal->x != normal2.x || normal->y != normal2.y || normal->z != normal2.z)
            ++__jo_test_ray_mismatch;
        return (hit);
    }
#else
    return (jo_3d_mesh_ray_hit_in(mesh, planes, true, true, o, d, best, normal));
#endif
}

jo_3d_ray_plane                             *jo_3d_mesh_create_ray_planes(const jo_3d_mesh * const mesh)
{
    jo_3d_ray_plane                         *planes;
    jo_3d_ray_group                         *group;
    const jo_3d_polygon                     *p;
    const jo_pos3D_fixed                    *a;
    const jo_fixed                          *v;
    unsigned int                            k;
    int                                     i;
    int                                     j;

    if (mesh->data.polygon_count == 0)
        return (JO_NULL);
    // (after the planes: the boxes of the groups of JO_3D_RAY_PLANE_GROUP polygons, then of JO_3D_RAY_PLANE_BIG_GROUP polygons,
    // see jo_3d_mesh_ray_hit_in())
    planes = (jo_3d_ray_plane *)jo_malloc(mesh->data.polygon_count * sizeof(jo_3d_ray_plane) +
                                          (JO_3D_RAY_PLANE_GROUPS(mesh->data.polygon_count) +
                                           JO_3D_RAY_PLANE_BIG_GROUPS(mesh->data.polygon_count)) * sizeof(jo_3d_ray_group));
    if (planes == JO_NULL)
        return (JO_NULL);
    for (k = 0, p = mesh->data.polygons; k < mesh->data.polygon_count; ++k, ++p)
    {
        // (as in jo_3d_mesh_ray_hit_in(): the normal Q14, n.a with the whole units of a vertex)
        planes[k].nx = (short)(p->normal.x >> 2);
        planes[k].ny = (short)(p->normal.y >> 2);
        planes[k].nz = (short)(p->normal.z >> 2);
        planes[k].unused = 0;
        a = &mesh->data.points[p->vertices[0]];
        planes[k].d = planes[k].nx * jo_fixed2int(a->x) + planes[k].ny * jo_fixed2int(a->y) + planes[k].nz * jo_fixed2int(a->z);
        for (j = 0; j < 3; ++j)
        {
            planes[k].box[j] = 0x7fff;
            planes[k].box[j + 3] = -0x7fff;
        }
        for (i = 0; i < 4; ++i)
        {
            v = (const jo_fixed *)&mesh->data.points[p->vertices[i]];
            for (j = 0; j < 3; ++j)
            {
                planes[k].box[j] = (short)JO_MAX(JO_MIN(planes[k].box[j], jo_fixed2int(v[j]) - 1), -0x7fff);
                planes[k].box[j + 3] = (short)JO_MIN(JO_MAX(planes[k].box[j + 3], jo_fixed2int(v[j]) + 1), 0x7fff);
            }
        }
    }
    // The box of each group: the boxes of its polygons together
    for (k = 0; k < JO_3D_RAY_PLANE_GROUPS(mesh->data.polygon_count); ++k)
    {
        group = (jo_3d_ray_group *)&JO_3D_RAY_GROUPS(planes, mesh->data.polygon_count)[k];
        for (j = 0; j < 3; ++j)
        {
            group->box[j] = 0x7fff;
            group->box[j + 3] = -0x7fff;
        }
        for (i = (int)k * JO_3D_RAY_PLANE_GROUP; i < (int)mesh->data.polygon_count && i < (int)(k + 1) * JO_3D_RAY_PLANE_GROUP; ++i)
            for (j = 0; j < 3; ++j)
            {
                group->box[j] = JO_MIN(group->box[j], planes[i].box[j]);
                group->box[j + 3] = JO_MAX(group->box[j + 3], planes[i].box[j + 3]);
            }
    }
    // The box of each big group: the boxes of its groups together
    for (k = 0; k < JO_3D_RAY_PLANE_BIG_GROUPS(mesh->data.polygon_count); ++k)
    {
        group = (jo_3d_ray_group *)&JO_3D_RAY_BIG_GROUPS(planes, mesh->data.polygon_count)[k];
        for (j = 0; j < 3; ++j)
        {
            group->box[j] = 0x7fff;
            group->box[j + 3] = -0x7fff;
        }
        for (i = (int)k * (JO_3D_RAY_PLANE_BIG_GROUP / JO_3D_RAY_PLANE_GROUP);
             i < (int)JO_3D_RAY_PLANE_GROUPS(mesh->data.polygon_count) && i < (int)(k + 1) * (JO_3D_RAY_PLANE_BIG_GROUP / JO_3D_RAY_PLANE_GROUP); ++i)
            for (j = 0; j < 3; ++j)
            {
                group->box[j] = JO_MIN(group->box[j], JO_3D_RAY_GROUPS(planes, mesh->data.polygon_count)[i].box[j]);
                group->box[j + 3] = JO_MAX(group->box[j + 3], JO_3D_RAY_GROUPS(planes, mesh->data.polygon_count)[i].box[j + 3]);
            }
    }
    return (planes);
}

/** @brief The rectangle of jo_3d_set_view_rect() (see jo_3d_get_view_rect()) */
static jo_3d_rect                           __jo_3d_view_rect_value;

bool                                        jo_3d_get_view_rect(jo_3d_rect * const rect)
{
    if (!__jo_3d_view_rect.enabled)
        return (false);
    *rect = __jo_3d_view_rect_value;
    return (true);
}

void                                        jo_3d_set_view_rect(const jo_3d_rect * const rect)
{
    int                                     k;
    int                                     edges[4];

    __jo_3d_view_rect.enabled = rect != JO_NULL;
    if (rect == JO_NULL)
        return;
    __jo_3d_view_rect_value = *rect;
    __jo_3d_view_rect.empty = rect->left > rect->right || rect->top > rect->bottom;
    edges[0] = rect->left - __jo_screen.width_2;
    edges[1] = rect->right + 1 - __jo_screen.width_2;
#ifdef JO_PC
    // (a rectangle of the screen of the game; what goes to its side goes on beside it)
    edges[0] = rect->left - jo_pc_projection_width_2() - (rect->left == 0 ? __jo_pc_beside() : 0);
    edges[1] = rect->right + 1 - jo_pc_projection_width_2() + (rect->right == __jo_screen.width - 2 * __jo_pc_beside() - 1 ? __jo_pc_beside() : 0);
#endif
    edges[2] = rect->top - __jo_screen.height_2;
    edges[3] = rect->bottom + 1 - __jo_screen.height_2;
    for (k = 0; k < 4; ++k)
    {
        __jo_3d_view_rect.k[k] = jo_fixed_div(jo_int2fixed(edges[k]), __jo_vdp1_projection_distance);
        __jo_3d_view_rect.margin[k] = JO_FIXED_1 + jo_fixed_mult(__jo_3d_view_rect.k[k], __jo_3d_view_rect.k[k]) / 2;
    }
}

/** @brief Check if a sphere is outside of the rectangle of jo_3d_set_view_rect()
 *  @param r The rectangle (of the master CPU, or its copy for the slave CPU)
 *  @param center Center (view space)
 *  @param radius Radius
 */
static bool                                 jo_3d_is_sphere_out_of_view_rect(const jo_3d_view_rect_planes * const r, const jo_pos3D_fixed * const center,
                                                                             const jo_fixed radius)
{
    // The camera in the sphere (the building of the camera): seen
    if (center->z - radius < JO_FIXED_8)
        return (false);
    if (r->empty)
        return (true);
    // The 4 planes through the camera and the edges of the rectangle: x = k * z (y = k * z)
    if (center->x - jo_fixed_mult(center->z, r->k[0]) < -jo_fixed_mult(radius, r->margin[0]) ||
        center->x - jo_fixed_mult(center->z, r->k[1]) > jo_fixed_mult(radius, r->margin[1]) ||
        center->y - jo_fixed_mult(center->z, r->k[2]) < -jo_fixed_mult(radius, r->margin[2]) ||
        center->y - jo_fixed_mult(center->z, r->k[3]) > jo_fixed_mult(radius, r->margin[3]))
        return (true);
    return (false);
}

/** @brief Smallest size on the screen of the objects tested (see jo_3d_set_min_screen_size()), 0: none */
static jo_fixed                             __jo_3d_min_screen_size = JO_FIXED_1;

void                                        jo_3d_set_min_screen_size(const jo_fixed pixels)
{
    __jo_3d_min_screen_size = pixels > 0 ? pixels : 0;
}

/** @brief Check if an object is smaller on the screen than jo_3d_set_min_screen_size(), without division: its size on the
 *  screen is at most 2 x half x (pd + the longest half side of the view) / its nearest depth (an object near the side of the
 *  view is seen bigger); 3 for 2: the margin of its own depth (its nearest point is nearer than its center)
 *  @param half Half size of the object (view space)
 *  @param nearest Depth of its nearest point (above 0)
 *  @param scale Projection distance + the longest half side of the view (Q16.16 pixels)
 */
static  __jo_force_inline bool              jo_3d_is_too_small(const unsigned int half, const unsigned int nearest, const unsigned int scale)
{
    const unsigned long long                size = (unsigned long long)half * scale;

    // (unsigned: signed, GCC 8 multiplied the sign of a value chosen by a test too, 3 products for one)
    return (JO_MULT_BY_2(size) + size < (unsigned long long)nearest * (unsigned int)__jo_3d_min_screen_size);
}

/** @brief Check if a sphere can be seen (see jo_3d_is_sphere_visible())
 *  @param r The rectangle of jo_3d_set_view_rect() (of the master CPU, or its copy for the slave CPU)
 *  @param pd Projection distance (of the CPU that draws)
 */
static bool                                 jo_3d_is_sphere_visible_in(const jo_3d_view_rect_planes * const r, jo_3d_screen_planes * const s,
                                                                       const jo_pos3D_fixed * const center, const jo_fixed radius,
                                                                       const jo_fixed max_distance, const jo_fixed pd)
{
    if (center->z + radius < JO_FIXED_8 || center->z - radius > max_distance)
        return (false);
    // Side planes |x| = kx * z: the distance to a plane is (|x| - kx * z) / sqrt(1 + kx * kx), and sqrt(1 + a) <= 1 + a / 2
    if (s->projection_distance != pd || s->height_2 != __jo_screen.height_2)
    {
        s->projection_distance = pd;
        s->height_2 = __jo_screen.height_2;
        s->kx = jo_fixed_div(jo_int2fixed(__jo_screen.width_2), s->projection_distance);
        s->ky = jo_fixed_div(jo_int2fixed(__jo_screen.height_2), s->projection_distance);
        s->margin_x = JO_FIXED_1 + jo_fixed_mult(s->kx, s->kx) / 2;
        s->margin_y = JO_FIXED_1 + jo_fixed_mult(s->ky, s->ky) / 2;
    }
    if (JO_ABS(center->x) - jo_fixed_mult(center->z, s->kx) > jo_fixed_mult(radius, s->margin_x))
        return (false);
    // Top and bottom planes |y| = ky * z
    if (JO_ABS(center->y) - jo_fixed_mult(center->z, s->ky) > jo_fixed_mult(radius, s->margin_y))
        return (false);
    // The rectangle where the objects can be seen (the door of the building of the camera)
    if (r->enabled && jo_3d_is_sphere_out_of_view_rect(r, center, radius))
        return (false);
    // (last: only the spheres on the screen pay for it)
    return (__jo_3d_min_screen_size <= 0 || center->z <= radius ||
            !jo_3d_is_too_small(radius, center->z - radius, pd + JO_MULT_BY_65536(JO_MAX(__jo_screen.width_2, __jo_screen.height_2))));
}

bool                                        jo_3d_is_sphere_visible(const jo_pos3D_fixed * const center, const jo_fixed radius, const jo_fixed max_distance)
{
    return (jo_3d_is_sphere_visible_in(&__jo_3d_view_rect, &__jo_3d_screen_planes, center, radius, max_distance,
                                       __jo_vdp1_projection_distance));
}

bool                                        jo_3d_slave_is_sphere_visible(const jo_pos3D_fixed * const center, const jo_fixed radius, const jo_fixed max_distance)
{
    jo_3d_view_rect_planes                  r;

    // (written by the master CPU: read without the cache of the slave CPU, it may keep the copy of a previous frame; the
    // whole rectangle only when it is enabled, it is not most of the time)
    r.enabled = ((const volatile jo_3d_view_rect_planes *)JO_CACHE_THROUGH(&__jo_3d_slave_view_rect))->enabled;
    if (r.enabled)
        r = *(const volatile jo_3d_view_rect_planes *)JO_CACHE_THROUGH(&__jo_3d_slave_view_rect);
#ifdef JO_COMPILE_WITH_DUAL_CPU_SUPPORT
    return (jo_3d_is_sphere_visible_in(&r, &__jo_3d_slave_screen_planes, center, radius, max_distance,
                                       __jo_3d_slave_projection_distance));
#else
    // (no slave CPU: the master CPU runs its jobs)
    return (jo_3d_is_sphere_visible_in(&r, &__jo_3d_slave_screen_planes, center, radius, max_distance,
                                       __jo_vdp1_projection_distance));
#endif
}

/** @brief The largest values of the matrix and projection distance of jo_3d_is_bounding_box_seen(): its coefficients fit in 32
 *  bits (a scale of 16, a projection distance of 1024 pixels; beyond: always seen)
 */
# define JO_3D_BOX_MAX_MATRIX_VALUE          (1U << 20)
# define JO_3D_BOX_MAX_PROJECTION_DISTANCE   (1 << 26)
/** @brief The sums of the side tests of a box divided by 2^shift (4 of them: no overflow), the rounding down they lost (2 x
 *  4 x 1), the largest sum for jo_3d_is_box_too_small() (beyond: no overflow of its products, the box is not small) */
# define JO_3D_BOX_SPREAD_SHIFT              (2)
# define JO_3D_BOX_SPREAD_ROUNDING           (8)
# define JO_3D_BOX_SPREAD_MAX                (1ULL << 60)

/** @brief Tolerance of the orthogonality of the rows of a matrix (see jo_3d_matrix_stretch()): the dot products of 2 rows
 *  under 1/2^shift of the longest one squared */
# define JO_3D_STRETCH_ORTHOGONAL_SHIFT     (6)

/** @brief Dot product of two rows in Q16.16, with a 64-bit result. The sum of squares is unsigned. */
static __jo_force_inline long long          jo_3d_matrix_dot_wide(const jo_fixed * const a, const jo_fixed * const b, const bool unsigned_sum)
{
    unsigned int                            high;
    unsigned int                            low;

    jo_3d_mac_dot(a, b, &high, &low);
    if (unsigned_sum)
        return ((long long)(((unsigned long long)high << 16) | (low >> 16)));
    return ((long long)(int)high * 65536 + (low >> 16));
}

/** @brief Largest stretch of the 3 x 3 part of a matrix: a sphere of radius r around a point holds the transformed points
 *  of its sphere of radius r x stretch
 *  @param m Matrix
 *  @return The stretch (Q16.16, rounded up), 0: too big (more than 181)
 *  @remarks Orthogonal rows (a rotation with a scale per axis): the longest row (with the margin of the tolerance);
 *           otherwise the root of the sum of the squares of the 9 values (never less than the largest stretch)
 */
static jo_fixed                             jo_3d_matrix_stretch(jo_fixed (* const m)[3])
{
    long long                               s0;
    long long                               s1;
    long long                               s2;
    long long                               biggest;
    long long                               tolerance;
    long long                               squared;
    long long                               d01;
    long long                               d02;
    long long                               d12;

    s0 = jo_3d_matrix_dot_wide(m[0], m[0], true);
    s1 = jo_3d_matrix_dot_wide(m[1], m[1], true);
    s2 = jo_3d_matrix_dot_wide(m[2], m[2], true);
    biggest = JO_MAX(s0, JO_MAX(s1, s2));
    d01 = jo_3d_matrix_dot_wide(m[0], m[1], false);
    d02 = jo_3d_matrix_dot_wide(m[0], m[2], false);
    d12 = jo_3d_matrix_dot_wide(m[1], m[2], false);
    // (biggest >= 0: a logical shift, not a routine of libgcc)
    tolerance = (long long)((unsigned long long)biggest >> JO_3D_STRETCH_ORTHOGONAL_SHIFT);
    if (JO_ABS(d01) <= tolerance && JO_ABS(d02) <= tolerance && JO_ABS(d12) <= tolerance)
    {
        // (a rotation without a scale bigger than 1, the usual matrix: no root, sqrt(1 + 3 t) <= 1 + 2 t)
        if (biggest <= JO_FIXED_1 + tolerance)
            return ((jo_fixed)(JO_FIXED_1 + JO_MULT_BY_2(tolerance)));
        squared = biggest + JO_MULT_BY_2(tolerance);
    }
    else
        squared = s0 + s1 + s2;
    if (squared > JO_FIXED_MAX)
        return (0);
    return (jo_fixed_sqrt((jo_fixed)squared) + 1);
}

/** @brief Check if a sphere is outside of the side planes |a| = z x half / pd of a view by more than its radius: the
 *  distance to a plane is (|a| - z x half / pd) / sqrt(1 + (half / pd)²), and sqrt(1 + k²) <= 1 + k (all x pd: no division;
 *  the products of 32 bits values: dmuls.l, dmulu.l, not the 64 bits multiplication of libgcc)
 *  @param a Center: view space x or y
 *  @param z Center: view space depth
 *  @param radius Radius
 *  @param half The longest side of the view from the center of the projection (pixels)
 *  @param pd Projection distance
 */
static  __jo_force_inline bool              jo_3d_is_sphere_beyond_sides(const jo_fixed a, const jo_fixed z, const jo_fixed radius,
                                                                         const int half, const jo_fixed pd)
{
    const jo_fixed                          half_fixed = JO_MULT_BY_65536(half);

    return ((long long)JO_ABS(a) * pd > (long long)z * half_fixed + (long long)((unsigned long long)(unsigned int)radius * ((unsigned int)pd + (unsigned int)half_fixed)));
}

/** @brief Check if a bounding sphere can be seen with the matrix of a CPU in a window (see jo_3d_is_bounding_sphere_seen())
 *  @param ctx The CPU
 *  @param window The window it draws in
 *  @param stretch See jo_3d_matrix_stretch(), 0: not known (the sphere can be seen)
 */
static bool                                 jo_3d_is_bounding_sphere_seen_in(const jo_3d_cpu_context * const ctx, const int window,
                                                                             const jo_pos3D_fixed * const center, const jo_fixed radius, const jo_fixed stretch)
{
    const jo_vdp1_window                    *w;
    jo_pos3D_fixed                          v;
    jo_fixed                                r;
    int                                     cx;
    int                                     cy;
    int                                     right;
    int                                     bottom;
    int                                     half_x;
    int                                     half_y;

    if (radius <= 0 || stretch <= 0)
        return (true);
    r = (jo_fixed)JO_MIN((long long)JO_DIV_BY_65536((unsigned long long)((long long)radius * stretch)) + 1, (long long)JO_FIXED_MAX);
    // (a plain 32 bits value for GCC 8: taken from a 64 bits value, its products were 3 multiplications, not one)
    __asm__ ("" : "+r" (r));
    jo_3d_transform_point_by((const jo_fixed (*)[3])ctx->matrix, center, &v);
    // Behind the near plane (the polygons all behind are not drawn) or beyond the depth limit of the window
    w = &__jo_vdp1_windows[window];
    if ((long long)v.z + r < *ctx->near_z || (long long)v.z - r > w->zlimit)
        return (false);
    // The sides: the screen of the window around the center of its projection, as jo_3d_draw_polygons() (the rectangle of a
    // clipped window is in it: a sphere out of it is drawn, its polygons are dropped)
    right = w->screen ? w->right - w->left : __jo_vdp1_window_area_right(window);
    bottom = w->screen ? w->bottom - w->top : __jo_vdp1_window_area_bottom(window);
    cx = JO_3D_WINDOW_CX(w);
    cy = JO_3D_WINDOW_CY(w);
    half_x = JO_MAX(cx, right - cx);
    half_y = JO_MAX(cy, bottom - cy);
    if (jo_3d_is_sphere_beyond_sides(v.x, v.z, r, half_x, *ctx->projection_distance) ||
        jo_3d_is_sphere_beyond_sides(v.y, v.z, r, half_y, *ctx->projection_distance))
        return (false);
    // (last: only the spheres on the screen pay for it)
    return (__jo_3d_min_screen_size <= 0 || v.z <= r ||
            !jo_3d_is_too_small(r, v.z - r, *ctx->projection_distance + JO_MULT_BY_65536(JO_MAX(half_x, half_y))));
}

bool                                        jo_3d_is_bounding_sphere_seen(const jo_pos3D_fixed * const center, const jo_fixed radius)
{
    __jo_3d_master.matrix = JO_3D_CURRENT_MATRIX;
    return (jo_3d_is_bounding_sphere_seen_in(&__jo_3d_master, __jo_vdp1_current_window, center, radius, jo_3d_matrix_stretch(__jo_3d_master.matrix)));
}

jo_fixed                                    __jo_3d_get_matrix_stretch(void)
{
    return (jo_3d_matrix_stretch(JO_3D_CURRENT_MATRIX));
}

bool                                        __jo_3d_is_stretched_sphere_seen(const jo_pos3D_fixed * const center, const jo_fixed radius, const jo_fixed stretch)
{
    __jo_3d_master.matrix = JO_3D_CURRENT_MATRIX;
    return (jo_3d_is_bounding_sphere_seen_in(&__jo_3d_master, __jo_vdp1_current_window, center, radius, stretch));
}

bool                                        jo_3d_slave_is_bounding_sphere_seen(const jo_pos3D_fixed * const center, const jo_fixed radius)
{
#ifdef JO_COMPILE_WITH_DUAL_CPU_SUPPORT
    return (jo_3d_is_bounding_sphere_seen_in(&__jo_3d_slave, __jo_3d_slave_window, center, radius, jo_3d_matrix_stretch(__jo_3d_slave.matrix)));
#else
    // (no slave CPU: the master CPU runs its jobs)
    return (jo_3d_is_bounding_sphere_seen(center, radius));
#endif
}

/** @brief Absolute value as an unsigned value (no branch: (unsigned long long) of it stays a dmulu.l)
 *  @param x Value
 */
static  __jo_force_inline unsigned int      jo_3d_unsigned_abs(const int x)
{
    const unsigned int                      sign = (unsigned int)(x >> 31);

    return (((unsigned int)x ^ sign) - sign);
}

/** @brief Check if an oriented box is wholly outside of a side plane ±a x pd = z x half of a view: the plane function at the
 *  center minus its largest change over the box, Σ |pd x m[j][axis] ∓ half x m[j][z]| x h[j], is above 0 (no division)
 *  @param m The matrix (its values below JO_3D_BOX_MAX_MATRIX_VALUE: the coefficients fit in 32 bits)
 *  @param axis 0: x, 1: y
 *  @param a Center: view space x or y
 *  @param z Center: view space depth
 *  @param h Half sizes (the space of the object)
 *  @param half The longest side of the view from the center of the projection (pixels)
 *  @param pd Projection distance (below JO_3D_BOX_MAX_PROJECTION_DISTANCE)
 *  @param spread (positive + negative) / 2^JO_3D_BOX_SPREAD_SHIFT added: at least pd x the extent of the box on the axis / 2
 *  (|u - v| + |u + v| >= 2 |u|), for jo_3d_is_box_too_small()
 */
static  __jo_force_inline bool              jo_3d_is_box_beyond_sides(const jo_fixed (* const m)[3], const int axis, const jo_fixed a,
                                                                      const jo_fixed z, const jo_fixed * const h, const int half,
                                                                      const jo_fixed pd, unsigned long long * const spread)
{
    const long long                         along = (long long)a * pd;
    const long long                         depth = (long long)z * JO_MULT_BY_65536(half);
    unsigned long long                      positive;
    unsigned long long                      negative;
    jo_fixed                                p;
    jo_fixed                                q;
    int                                     j;

    positive = 0;
    negative = 0;
    for (j = 0; j < 3; ++j)
    {
        const unsigned int                  extent = (unsigned int)h[j];

        if (extent == 0)
            continue;
        // (p rounded down: one more covers it)
        p = (jo_fixed)(((long long)m[j][axis] * pd) >> 16);
        q = m[j][2] * half;
        positive += (unsigned long long)(jo_3d_unsigned_abs(p - q) + 1) * extent;
        negative += (unsigned long long)(jo_3d_unsigned_abs(p + q) + 1) * extent;
    }
    if ((along - depth > 0 && (unsigned long long)(along - depth) > positive) ||
        (-along - depth > 0 && (unsigned long long)(-along - depth) > negative))
        return (true);
    *spread += (positive >> JO_3D_BOX_SPREAD_SHIFT) + (negative >> JO_3D_BOX_SPREAD_SHIFT);
    return (false);
}

/** @brief Check if an oriented box is smaller on the screen than jo_3d_set_min_screen_size(), without division: its size on
 *  the screen is at most 2 x (its extents on the screen and in depth x pd) / its nearest depth; 3 for 2, as
 *  jo_3d_is_too_small()
 *  @param spread The sums of jo_3d_is_box_beyond_sides() (both axes)
 *  @param nearest Depth of its nearest point (above 0)
 *  @param ez Its extent in depth
 *  @param pd Projection distance
 *  @remarks Not inlined: inlined, GCC took its 32 bits values as 64 bits values (3 products for one); ez and pd unsigned:
 *           signed, GCC 8 multiplied the sign of ez too
 */
static __attribute__((noinline)) bool      jo_3d_is_box_too_small(const unsigned long long spread, const jo_fixed nearest, const unsigned int ez,
                                                                   const unsigned int pd)
{
    unsigned long long                      size;

    if (spread >= JO_3D_BOX_SPREAD_MAX)
        return (false);
    // (the sums rounded down: one more per term)
    size = JO_MULT_BY_2(spread) + JO_3D_BOX_SPREAD_ROUNDING + (unsigned long long)ez * pd;
    return (JO_MULT_BY_2(size) + size < (unsigned long long)(unsigned int)nearest * (unsigned int)__jo_3d_min_screen_size);
}

/** @brief Check if an oriented bounding box can be seen with the matrix of a CPU in a window (see jo_3d_is_bounding_box_seen())
 *  @param ctx The CPU
 *  @param window The window it draws in
 */
static bool                                 jo_3d_is_bounding_box_seen_in(const jo_3d_cpu_context * const ctx, const int window,
                                                                          const jo_pos3D_fixed * const center,
                                                                          const jo_pos3D_fixed * const half_size)
{
    const jo_fixed                          (*m)[3];
    const jo_fixed                          *h;
    const jo_vdp1_window                    *w;
    jo_pos3D_fixed                          v;
    unsigned long long                      depth_extent;
    unsigned long long                      spread;
    long long                               ez;
    int                                     cx;
    int                                     cy;
    int                                     right;
    int                                     bottom;
    int                                     j;

    m = (const jo_fixed (*)[3])ctx->matrix;
    h = (const jo_fixed *)half_size;
    if (h[0] < 0 || h[1] < 0 || h[2] < 0 || *ctx->projection_distance >= JO_3D_BOX_MAX_PROJECTION_DISTANCE)
        return (true);
    depth_extent = 0;
    for (j = 0; j < 3; ++j)
    {
        if (jo_3d_unsigned_abs(m[j][0]) >= JO_3D_BOX_MAX_MATRIX_VALUE || jo_3d_unsigned_abs(m[j][1]) >= JO_3D_BOX_MAX_MATRIX_VALUE ||
            jo_3d_unsigned_abs(m[j][2]) >= JO_3D_BOX_MAX_MATRIX_VALUE)
            return (true);
        depth_extent += (unsigned long long)jo_3d_unsigned_abs(m[j][2]) * (unsigned int)h[j];
    }
    jo_3d_transform_point_by(m, center, &v);
    ez = (long long)(depth_extent >> 16) + 1;
    w = &__jo_vdp1_windows[window];
    if ((long long)v.z + ez < *ctx->near_z || (long long)v.z - ez > w->zlimit)
        return (false);
    right = w->screen ? w->right - w->left : __jo_vdp1_window_area_right(window);
    bottom = w->screen ? w->bottom - w->top : __jo_vdp1_window_area_bottom(window);
    cx = JO_3D_WINDOW_CX(w);
    cy = JO_3D_WINDOW_CY(w);
    spread = 0;
    if (jo_3d_is_box_beyond_sides(m, 0, v.x, v.z, h, JO_MAX(cx, right - cx), *ctx->projection_distance, &spread) ||
        jo_3d_is_box_beyond_sides(m, 1, v.y, v.z, h, JO_MAX(cy, bottom - cy), *ctx->projection_distance, &spread))
        return (false);
    // (last: only the boxes on the screen pay for it)
    return (__jo_3d_min_screen_size <= 0 || (long long)v.z <= ez ||
            !jo_3d_is_box_too_small(spread, v.z - (jo_fixed)ez, (unsigned int)ez, (unsigned int)*ctx->projection_distance));
}

bool                                        jo_3d_is_bounding_box_seen(const jo_pos3D_fixed * const center, const jo_pos3D_fixed * const half_size)
{
    __jo_3d_master.matrix = JO_3D_CURRENT_MATRIX;
    return (jo_3d_is_bounding_box_seen_in(&__jo_3d_master, __jo_vdp1_current_window, center, half_size));
}

bool                                        jo_3d_slave_is_bounding_box_seen(const jo_pos3D_fixed * const center,
                                                                             const jo_pos3D_fixed * const half_size)
{
#ifdef JO_COMPILE_WITH_DUAL_CPU_SUPPORT
    return (jo_3d_is_bounding_box_seen_in(&__jo_3d_slave, __jo_3d_slave_window, center, half_size));
#else
    // (no slave CPU: the master CPU runs its jobs)
    return (jo_3d_is_bounding_box_seen(center, half_size));
#endif
}

bool                                        jo_3d_draw_standing_sprite(const int sprite_id, const jo_pos3D_fixed * const foot, const jo_fixed width,
                                                                       const jo_fixed height, const jo_fixed sway, const bool flip)
{
    jo_pos3D_fixed                          v;
    jo_pos2D_fixed                          points[4];
    jo_vdp1_sprite_attribute                attr;
    jo_fixed                                k;
    int                                     w;
    int                                     h;

    // (as the slave CPU version: jo_3d_mipmap() reads the tables of the sprite)
    if (sprite_id < 0 || sprite_id >= JO_MAX_SPRITE)
        return (false);
#ifdef JO_DEBUG
    if (__JO_SPRITE_IS_MISSING(sprite_id))
        return (false);
#endif
    if (!jo_3d_standing_sprite_foot(JO_3D_CURRENT_MATRIX, foot, &v, &k, __jo_vdp1_projection_distance) ||
        !jo_3d_standing_sprite_points(&v, k, width, height, sway, flip, points, &w, &h))
        return (false);
    // Far away: a smaller copy of the texture (the command of jo_sprite_draw_4p_fixed(), its colors in their bank when it fades)
    __jo_sprite_attributes_of(&attr, jo_3d_mipmap(sprite_id, w, h), &__jo_sprite_attributes);
    jo_3d_fade_attribute(&attr, &__jo_3d_fade, sprite_id, v.z);
#ifdef JO_PC
    __jo_pc_stands = true;
#endif
    __jo_vdp1_draw_sprite_4p(points, v.z, &attr);
#ifdef JO_PC
    __jo_pc_stands = false;
#endif
    return (true);
}

jo_3d_mesh                                  *jo_3d_create_indexed_mesh(const unsigned int point_count, const unsigned int polygon_count)
{
    jo_3d_mesh                              *mesh;

    mesh = (jo_3d_mesh *)jo_malloc(sizeof(*mesh));
    if (mesh == JO_NULL)
        return (JO_NULL);
    jo_memset(mesh, 0, sizeof(*mesh));
    mesh->data.point_count = point_count;
    mesh->data.points = (jo_pos3D_fixed *)jo_malloc(point_count * sizeof(*mesh->data.points));
    mesh->data.polygon_count = polygon_count;
    mesh->data.polygons = (jo_3d_polygon *)jo_malloc(polygon_count * sizeof(*mesh->data.polygons));
    mesh->data.attributes = (jo_3d_polygon_attribute *)jo_malloc(polygon_count * sizeof(*mesh->data.attributes));
    if (mesh->data.points == JO_NULL || mesh->data.polygons == JO_NULL || mesh->data.attributes == JO_NULL)
    {
        // (only the blocks that were allocated: jo_free(JO_NULL) would corrupt the heap without JO_DEBUG)
        if (mesh->data.points != JO_NULL)
            jo_free(mesh->data.points);
        if (mesh->data.polygons != JO_NULL)
            jo_free(mesh->data.polygons);
        if (mesh->data.attributes != JO_NULL)
            jo_free(mesh->data.attributes);
        jo_free(mesh);
        return (JO_NULL);
    }
    jo_memset(mesh->data.points, 0, point_count * sizeof(*mesh->data.points));
    jo_memset(mesh->data.polygons, 0, polygon_count * sizeof(*mesh->data.polygons));
    jo_memset(mesh->data.attributes, 0, polygon_count * sizeof(*mesh->data.attributes));
    return (mesh);
}

/** @brief The pool of the small sets of gouraud tables (up to JO_3D_GOURAUD_SMALL_LINES lines: 2 tables a line): one
 *  sprite of JO_3D_GOURAUD_POOL_LINES lines shared by the models (a sprite per model used up the sprites: 1000 small
 *  models, 1600 sprites) */
#define JO_3D_GOURAUD_POOL_LINES                (256)
#define JO_3D_GOURAUD_SMALL_LINES               (JO_3D_GOURAUD_POOL_LINES / 2)
/** @brief Width of a sprite of gouraud tables (2 tables of 4 colors per line) */
#define JO_3D_GOURAUD_SPRITE_WIDTH              (8)
static int                                  __jo_3d_gouraud_pool_sprite = -1;
static unsigned int                         __jo_3d_gouraud_pool_used = 0;
/** @brief The small sets given back out of order (not the last one of the pool: the models of a streamed world, freed in
 *  any order, used up the VRAM with new pools): their places, used again by the next sets as big or smaller */
#define JO_3D_GOURAUD_HOLES                     (96)
typedef struct
{
    unsigned short                          adr;
    unsigned short                          lines;
}                                           jo_3d_gouraud_hole;
static jo_3d_gouraud_hole                   __jo_3d_gouraud_holes[JO_3D_GOURAUD_HOLES];
static unsigned int                         __jo_3d_gouraud_hole_count = 0;

void                                        __jo_3d_gouraud_pool_freed(const int sprite_id)
{
    if (sprite_id <= __jo_3d_gouraud_pool_sprite)
    {
        __jo_3d_gouraud_pool_sprite = -1;
        // (the holes may be in the sprites freed)
        __jo_3d_gouraud_hole_count = 0;
    }
}

/** @brief A place for a small set of lines in the holes (the smallest one big enough, the rest of the hole kept), 0: none */
static unsigned short                       jo_3d_gouraud_hole_take(const unsigned int lines)
{
    unsigned int                            k;
    int                                     best;
    unsigned short                          adr;

    best = -1;
    for (JO_ZERO(k); k < __jo_3d_gouraud_hole_count; ++k)
        if (__jo_3d_gouraud_holes[k].lines >= lines && (best < 0 || __jo_3d_gouraud_holes[k].lines < __jo_3d_gouraud_holes[best].lines))
            best = (int)k;
    if (best < 0)
        return (0);
    adr = __jo_3d_gouraud_holes[best].adr;
    __jo_3d_gouraud_holes[best].adr = (unsigned short)(adr + lines * 2);
    __jo_3d_gouraud_holes[best].lines = (unsigned short)(__jo_3d_gouraud_holes[best].lines - lines);
    if (__jo_3d_gouraud_holes[best].lines == 0)
        __jo_3d_gouraud_holes[best] = __jo_3d_gouraud_holes[--__jo_3d_gouraud_hole_count];
    return (adr);
}

/** @brief Two holes side by side made one (a bigger set fits there) */
static bool                                 jo_3d_gouraud_hole_merge(void)
{
    unsigned int                            i;
    unsigned int                            j;

    for (JO_ZERO(i); i < __jo_3d_gouraud_hole_count; ++i)
        for (JO_ZERO(j); j < __jo_3d_gouraud_hole_count; ++j)
            if (i != j && (unsigned int)(__jo_3d_gouraud_holes[i].adr + __jo_3d_gouraud_holes[i].lines * 2) == __jo_3d_gouraud_holes[j].adr)
            {
                __jo_3d_gouraud_holes[i].lines = (unsigned short)(__jo_3d_gouraud_holes[i].lines + __jo_3d_gouraud_holes[j].lines);
                __jo_3d_gouraud_holes[j] = __jo_3d_gouraud_holes[--__jo_3d_gouraud_hole_count];
                return (true);
            }
    return (false);
}

/** @brief A small set given back: a hole (lost if there are too many; lines 0: none), the holes at the end of the pool
 *  given back to it */
static void                                 jo_3d_gouraud_hole_give(const unsigned short adr, const unsigned int lines, const unsigned int base)
{
    unsigned int                            k;
    bool                                    merged;

    if (lines > 0 && __jo_3d_gouraud_hole_count < JO_3D_GOURAUD_HOLES)
    {
        __jo_3d_gouraud_holes[__jo_3d_gouraud_hole_count].adr = adr;
        __jo_3d_gouraud_holes[__jo_3d_gouraud_hole_count++].lines = (unsigned short)lines;
    }
    while (jo_3d_gouraud_hole_merge())
        ;
    do
    {
        merged = false;
        // (only a hole of the current pool: a hole of a pool before it can end where it begins, the VRAM of the sprites
        // is contiguous)
        for (JO_ZERO(k); k < __jo_3d_gouraud_hole_count && !merged; ++k)
            if (__jo_3d_gouraud_pool_sprite >= 0 && __jo_3d_gouraud_holes[k].adr >= base &&
                __jo_3d_gouraud_holes[k].lines <= __jo_3d_gouraud_pool_used &&
                (unsigned int)(__jo_3d_gouraud_holes[k].adr + __jo_3d_gouraud_holes[k].lines * 2) == base + __jo_3d_gouraud_pool_used * 2)
            {
                __jo_3d_gouraud_pool_used -= __jo_3d_gouraud_holes[k].lines;
                __jo_3d_gouraud_holes[k] = __jo_3d_gouraud_holes[--__jo_3d_gouraud_hole_count];
                merged = true;
            }
    }
    while (merged);
}

/** @brief Check if gouraud tables have their own sprite: a big set, or a set added without colors (see
 *  jo_3d_add_gouraud_tables()); else a set of the pool */
static bool                                 jo_3d_gouraud_own_sprite(const unsigned short adr, const unsigned int lines)
{
    int                                     id;

    if (lines > JO_3D_GOURAUD_SMALL_LINES)
        return (true);
    for (id = jo_get_last_sprite_id(); id >= 0; --id)
        if (__jo_sprite_def[id].adr == adr && __jo_sprite_def[id].width == JO_3D_GOURAUD_SPRITE_WIDTH &&
            __jo_sprite_def[id].height == lines && id != __jo_3d_gouraud_pool_sprite)
            return (true);
    return (false);
}

void                                        jo_3d_free_gouraud_tables(const unsigned short adr, const unsigned int count)
{
    unsigned int                            lines;
    unsigned int                            base;
    int                                     id;

    if (adr == 0 || count == 0)
        return;
    lines = (count + 1) / 2;
    // A small set (in a shared sprite): the last one of the pool given back, else a hole for the next sets (the sets of a
    // level freed in the reverse order of their loading, the models of a streamed world in any order). Not a small set
    // added without colors: its own sprite (a hole there was used again after the sprite was freed, by the next sets)
    if (!jo_3d_gouraud_own_sprite(adr, lines))
    {
        base = __jo_3d_gouraud_pool_sprite >= 0 ? __jo_sprite_def[__jo_3d_gouraud_pool_sprite].adr : 0;
        if (__jo_3d_gouraud_pool_sprite >= 0 && adr >= base && lines <= __jo_3d_gouraud_pool_used &&
            adr + lines * 2 == base + __jo_3d_gouraud_pool_used * 2)
        {
            __jo_3d_gouraud_pool_used -= lines;
            jo_3d_gouraud_hole_give(adr, 0, base);
            return;
        }
        jo_3d_gouraud_hole_give(adr, lines, base);
        return;
    }
    // Its own sprite: given back when it is the last one
    id = jo_get_last_sprite_id();
    if (id > 0 && id != __jo_3d_gouraud_pool_sprite && __jo_sprite_def[id].adr == adr)
        jo_sprite_free_from(id);
}

JO_LOW_WORK_RAM_CODE
unsigned short                              jo_3d_add_gouraud_tables(const jo_color * const tables, const unsigned int count)
{
    jo_img                                  img;
    jo_color                                *zero;
    int                                     id;
    unsigned int                            lines;
    unsigned short                          adr;

    // A sprite of 8 pixels per line holds 2 tables per line
    lines = (count + 1) / 2;
    if (tables != JO_NULL && lines <= JO_3D_GOURAUD_SMALL_LINES)
    {
        // A small set: in a hole of the sets given back, or in the shared sprite (a new one when it is full)
        if ((adr = jo_3d_gouraud_hole_take(lines)) != 0)
        {
            jo_memcpy((void *)(JO_VDP1_VRAM + JO_MULT_BY_8(adr)), tables, count * 4 * sizeof(jo_color));
            return (adr);
        }
        if (__jo_3d_gouraud_pool_sprite < 0 || __jo_3d_gouraud_pool_used + lines > JO_3D_GOURAUD_POOL_LINES)
        {
            if (jo_3d_add_gouraud_tables(JO_NULL, JO_3D_GOURAUD_POOL_LINES * 2) == 0)
                return (0);
            __jo_3d_gouraud_pool_sprite = jo_get_last_sprite_id();
            __jo_3d_gouraud_pool_used = 0;
        }
        adr = (unsigned short)(__jo_sprite_def[__jo_3d_gouraud_pool_sprite].adr + __jo_3d_gouraud_pool_used * 2);
        jo_memcpy((void *)(JO_VDP1_VRAM + JO_MULT_BY_8(adr)), tables, count * 4 * sizeof(jo_color));
        __jo_3d_gouraud_pool_used += lines;
        return (adr);
    }
    zero = JO_NULL;
    // (no tables, or an odd count: a copy with a full last line, the sprite reads 8 colors per line, 4 after the tables)
    if (tables == JO_NULL || (count & 1))
    {
        zero = (jo_color *)jo_malloc(((count + 1) / 2) * 8 * sizeof(jo_color));
        if (zero == JO_NULL)
            return (0);
        jo_memset(zero, 0, ((count + 1) / 2) * 8 * sizeof(jo_color));
        if (tables != JO_NULL)
            jo_memcpy(zero, tables, count * 4 * sizeof(jo_color));
    }
    img.width = JO_3D_GOURAUD_SPRITE_WIDTH;
    img.height = lines;
    img.data = zero != JO_NULL ? zero : (jo_color *)tables;
    id = jo_sprite_add(&img);
    if (zero != JO_NULL)
        jo_free(zero);
    if (id < 0)
        return (0);
    return (__jo_sprite_def[id].adr);
}

#ifdef JO_COMPILE_WITH_3D_FOG_SUPPORT
/*
** Fog (see jo_3d_set_fog())
*/

bool                                        jo_3d_set_fog(const jo_color color, const jo_fixed start, const jo_fixed end, const unsigned int max_polygons)
{
    unsigned int                            per_frame;
    unsigned short                          tables;

    if (end - start < JO_3D_FOG_MIN_RANGE)
        return (false);
    per_frame = max_polygons == 0 ? JO_3D_FOG_DEFAULT_POLYGONS : max_polygons;
    if (__jo_3d_fog_mean_colors == JO_NULL)
    {
        __jo_3d_fog_mean_colors = (unsigned short *)jo_malloc(JO_MAX_SPRITE * sizeof(unsigned short));
        if (__jo_3d_fog_mean_colors == JO_NULL)
            return (false);
        jo_memset(__jo_3d_fog_mean_colors, 0, JO_MAX_SPRITE * sizeof(unsigned short));
    }
    if (per_frame > __jo_3d_fog_tables_per_frame)
    {
        // (the old tables: drawn by the frames in progress, given back when they are the last sprite)
        __jo_3d_fog.enabled = false;
        if (__jo_3d_fog_tables != 0)
            jo_3d_free_gouraud_tables(__jo_3d_fog_tables, __jo_3d_fog_tables_per_frame * JO_3D_CLIP_GOURAUD_SETS);
        JO_ZERO(__jo_3d_fog_tables_per_frame);
        tables = jo_3d_add_gouraud_tables(JO_NULL, per_frame * JO_3D_CLIP_GOURAUD_SETS);
        __jo_3d_fog_tables = tables;
        if (tables == 0)
            return (false);
        __jo_3d_fog_tables_per_frame = per_frame;
        JO_ZERO(__jo_3d_fog_table_base);
        __jo_3d_master.fog_table_first = 0;
        JO_ZERO(__jo_3d_master.fog_table_count);
    }
    __jo_3d_fog.color = (unsigned short)(color | JO_COLOR_SATURN_MSB);
    __jo_3d_fog.start = start;
    __jo_3d_fog.end = end;
    __jo_3d_fog.scale = (unsigned int)(((unsigned long long)JO_3D_FOG_CURVE_STEPS << (32 + JO_3D_FOG_FRACTION_BITS)) / (unsigned int)(end - start));
    if (!__jo_3d_fog.curve_set)
        jo_3d_set_fog_curve(JO_3D_FOG_LINEAR);
    __jo_3d_fog.enabled = true;
    return (true);
}

void                                        jo_3d_disable_fog(void)
{
    __jo_3d_fog.enabled = false;
}

void                                        jo_3d_set_fog_curve(const jo_3d_fog_curve curve)
{
    int                                     i;

    if (curve > JO_3D_FOG_LINEAR && curve <= JO_3D_FOG_SQUARED)
    {
        jo_3d_set_fog_custom_curve(__jo_3d_fog_curves[curve - 1]);
        return;
    }
    for (JO_ZERO(i); i < JO_3D_FOG_CURVE_POINTS; ++i)
        __jo_3d_fog.curve[i] = (unsigned short)(i * (JO_3D_FOG_OPAQUE / JO_3D_FOG_CURVE_STEPS));
    __jo_3d_fog.curve_set = true;
}

void                                        jo_3d_set_fog_custom_curve(const unsigned short factors[JO_3D_FOG_CURVE_POINTS])
{
    int                                     i;

    for (JO_ZERO(i); i < JO_3D_FOG_CURVE_POINTS; ++i)
        __jo_3d_fog.curve[i] = (unsigned short)JO_MIN(factors[i], JO_3D_FOG_OPAQUE);
    __jo_3d_fog.curve_set = true;
}

void                                        jo_3d_set_fog_culling(const bool enabled)
{
    __jo_3d_fog.cull = enabled;
}

int                                         jo_3d_get_fog_factor(const jo_fixed depth)
{
    return (__jo_3d_fog.enabled ? jo_3d_fog_factor(&__jo_3d_fog, depth) : 0);
}

unsigned int                                jo_3d_get_fog_polygon_count(void)
{
    return (__jo_3d_fog_last_count);
}
#endif /* JO_COMPILE_WITH_3D_FOG_SUPPORT */

/** @brief A point or an axis made flat along the light: y goes down */
static  __jo_force_inline void      jo_3d_flatten(const jo_pos3D_fixed * const from, jo_pos3D_fixed * const to, const jo_fixed light_x, const jo_fixed light_z)
{
    to->x = from->x - jo_fixed_mult(from->y, light_x);
    JO_ZERO(to->y);
    to->z = from->z - jo_fixed_mult(from->y, light_z);
}

void                                jo_3d_place_shadow_matrix(const jo_pos3D_fixed * const position, const jo_pos3D_fixed * const x_axis,
                                                              const jo_pos3D_fixed * const y_axis, const jo_pos3D_fixed * const z_axis,
                                                              const jo_fixed light_x, const jo_fixed light_z, const jo_fixed ground_y)
{
    jo_pos3D_fixed                  place[4];

    place[0] = *position;
    place[0].y -= ground_y;
    jo_3d_flatten(&place[0], &place[0], light_x, light_z);
    place[0].y = ground_y;
    jo_3d_flatten(x_axis, &place[1], light_x, light_z);
    jo_3d_flatten(y_axis, &place[2], light_x, light_z);
    jo_3d_flatten(z_axis, &place[3], light_x, light_z);
    jo_3d_place_matrix(&place[0], &place[1], &place[2], &place[3]);
}

#endif /* !JO_COMPILE_WITH_3D_SUPPORT */

/*
** END OF FILE
*/
