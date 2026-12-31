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
/** @file bump.c
 *  @author Johannes Fetz
 *
 *  @brief Bump mapping of the 3D meshes by their colors (see jo/bump.h)
 */

#ifdef JO_COMPILE_WITH_3D_SUPPORT

#include <stdbool.h>
#include "jo/conf.h"
#include "jo/types.h"
#include "jo/sega_saturn.h"
#include "jo/smpc.h"
#include "jo/core.h"
#include "jo/tools.h"
#include "jo/malloc.h"
#include "jo/colors.h"
#include "jo/vdp1_command_pipeline.h"
#include "jo/sprites.h"
#include "jo/fs.h"
#include "jo/math.h"
#include "jo/list.h"
#include "jo/palette.h"
#include "jo/3d.h"
#include "jo/bump.h"

/*
** The file: "JBM1", u16 width, u16 height (multiples of 8), u8 count, 3 bytes reserved; count entries of 12 bytes (u8
** red, green, blue, reserved, s16 normal x, y, z (16384: 1), 2 bytes reserved); width x height pixels (u8: 1 to count),
** row by row. Big endian
*/
# define JO_BUMP_MAGIC                      (0x4A424D31)
# define JO_BUMP_HEADER_SIZE                (12)
# define JO_BUMP_ENTRY_SIZE                 (12)
# define JO_BUMP_WIDTH_AT                   (4)
# define JO_BUMP_HEIGHT_AT                  (6)
# define JO_BUMP_COUNT_AT                   (8)
# define JO_BUMP_NORMAL_AT                  (4)
/** @brief The banks of the polygons in the palettes of 256 colors (the color bank modes of 64 and 128 colors of the VDP1) */
# define JO_BUMP_PALETTE_COLORS             (256)
# define JO_BUMP_SMALL_BANK_COLORS          (64)
# define JO_BUMP_BIG_BANK_COLORS            (128)
/** @brief A normal of the material: Q14 (JO_BUMP_NORMAL_ONE), a jo_fixed: Q16 */
# define JO_BUMP_FIXED_TO_NORMAL_SHIFT      (2)
# define JO_BUMP_NORMAL_SHIFT               (14)
/** @brief A light of 255: the color of the material (brightness Q8) */
# define JO_BUMP_BRIGHTNESS_SHIFT           (8)
# define JO_BUMP_COMPONENT_MAX              (255)
/** @brief The shade of a polygon that turns away from the light: 4 x the cosine of its surface, the relief fades out
 *  before the polygon is in the shadow */
# define JO_BUMP_TERMINATOR_SHIFT           (2)
/** @brief Squares of the cosine of the highlight (jo_bump_set_light()) */
# define JO_BUMP_MIN_SHININESS              (1)
# define JO_BUMP_MAX_SHININESS              (6)

static int                                  __jo_bump_ambient = 64;
static int                                  __jo_bump_diffuse = 224;
static int                                  __jo_bump_specular = 96;
static int                                  __jo_bump_shininess = 4;

/** @brief The most meshes lit in a frame whose colors wait for the VBLANK (the next ones are written at once) */
# define JO_BUMP_LIT_MAX                    (16)
/** @brief The meshes lit since the last VBLANK: their colors are written in the color RAM at the VBLANK. Written by
 *  jo_bump_mesh_light() while the screen is displayed, the lines already displayed kept the colors of the frame before: a
 *  band of the object lit as in that frame, at a line that moved with the time the game took */
static const jo_bump_mesh                   *__jo_bump_lit[JO_BUMP_LIT_MAX];
static volatile int                         __jo_bump_lit_count = 0;
static bool                                 __jo_bump_vblank_added = false;

/** @brief Write the colors of the polygons of a mesh (computed by jo_bump_mesh_light()) in the color RAM */
static void                                 jo_bump_write_colors(const jo_bump_mesh * const bump)
{
    const jo_bump_material * const          material = bump->material;
    const unsigned short                    *from = bump->colors;
    volatile unsigned short                 *to;
    int                                     polygon;
    int                                     i;

    for (JO_ZERO(polygon); polygon < (int)bump->mesh->data.polygon_count; ++polygon)
    {
        to = (volatile unsigned short *)JO_VDP2_CRAM + bump->first_palette * JO_BUMP_PALETTE_COLORS + polygon * material->bank_colors + 1;
        for (JO_ZERO(i); i < material->count; ++i)
            *to++ = *from++;
    }
}

/** @brief VBLANK: the colors of the meshes lit in the frame */
static void                                 jo_bump_vblank(void)
{
    const int                               count = __jo_bump_lit_count;
    int                                     i;

    for (JO_ZERO(i); i < count; ++i)
        jo_bump_write_colors(__jo_bump_lit[i]);
    JO_ZERO(__jo_bump_lit_count);
}

static  __jo_force_inline unsigned int      jo_bump_u16(const unsigned char * const p)
{
    return (((unsigned int)p[0] << 8) | p[1]);
}

void                                        jo_bump_set_light(const int ambient, const int diffuse, const int specular, const int shininess)
{
    __jo_bump_ambient = JO_CLAMP(ambient, 0, JO_BUMP_COMPONENT_MAX);
    __jo_bump_diffuse = JO_CLAMP(diffuse, 0, JO_BUMP_COMPONENT_MAX);
    __jo_bump_specular = JO_CLAMP(specular, 0, JO_BUMP_COMPONENT_MAX);
    __jo_bump_shininess = JO_CLAMP(shininess, JO_BUMP_MIN_SHININESS, JO_BUMP_MAX_SHININESS);
}

bool                                        jo_bump_load_from_memory(jo_bump_material * const material, const unsigned char * const data,
                                                                     const int size)
{
    const unsigned char                     *entry;
    jo_img_8bits                            img;
    int                                     i;
    int                                     k;

    material->sprite_id = -1;
    material->count = 0;
    if (data == JO_NULL || size < JO_BUMP_HEADER_SIZE ||
        ((unsigned int)jo_bump_u16(data) << 16 | jo_bump_u16(data + 2)) != JO_BUMP_MAGIC)
    {
#ifdef JO_DEBUG
        jo_core_error("Not a bump material");
#endif
        return (false);
    }
    img.width = (unsigned short)jo_bump_u16(data + JO_BUMP_WIDTH_AT);
    img.height = (unsigned short)jo_bump_u16(data + JO_BUMP_HEIGHT_AT);
    material->count = data[JO_BUMP_COUNT_AT];
    material->bank_colors = material->count <= JO_BUMP_SMALL_BANK_ENTRIES ? JO_BUMP_SMALL_BANK_COLORS : JO_BUMP_BIG_BANK_COLORS;
    if (material->count < 1 || material->count > JO_BUMP_MAX_ENTRIES ||
        size < JO_BUMP_HEADER_SIZE + material->count * JO_BUMP_ENTRY_SIZE + img.width * img.height)
    {
#ifdef JO_DEBUG
        jo_core_error("Bump material truncated or wrong");
#endif
        material->count = 0;
        return (false);
    }
    for (JO_ZERO(i); i < material->count; ++i)
    {
        entry = data + JO_BUMP_HEADER_SIZE + i * JO_BUMP_ENTRY_SIZE;
        for (JO_ZERO(k); k < 3; ++k)
        {
            material->color[i][k] = entry[k];
            material->normal[i][k] = (short)jo_bump_u16(entry + JO_BUMP_NORMAL_AT + JO_MULT_BY_2(k));
        }
    }
    img.data = (unsigned char *)(data + JO_BUMP_HEADER_SIZE + material->count * JO_BUMP_ENTRY_SIZE);
    material->sprite_id = jo_sprite_add_8bits_image(&img);
    return (material->sprite_id >= 0);
}

void                                        jo_bump_material_flatten(jo_bump_material * const flat, const jo_bump_material * const material)
{
    register int                            i;

    *flat = *material;
    for (i = 0; i < flat->count; ++i)
    {
        flat->normal[i][0] = 0;
        flat->normal[i][1] = 0;
        flat->normal[i][2] = JO_BUMP_NORMAL_ONE;
    }
}

#ifdef JO_COMPILE_WITH_FS_SUPPORT

bool                                        jo_bump_load(jo_bump_material * const material, const char * const sub_dir, const char * const filename)
{
    char                                    *data;
    int                                     size;
    bool                                    loaded;

    data = jo_fs_read_file_in_dir(filename, sub_dir, &size);
    if (data == JO_NULL)
        return (false);
    loaded = jo_bump_load_from_memory(material, (const unsigned char *)data, size);
    jo_free(data);
    return (loaded);
}

#endif

/** @brief A point of a polygon of a mesh as a vector */
static  __jo_force_inline void              jo_bump_point(const jo_3d_mesh * const mesh, const int polygon, const int vertex,
                                                          jo_vector_fixed * const point)
{
    const jo_pos3D_fixed                    *p;

    p = &mesh->data.points[mesh->data.polygons[polygon].vertices[vertex]];
    point->x = p->x;
    point->y = p->y;
    point->z = p->z;
}

/** @brief The axes of a quad (the texture from its first vertex to the second: to the right, to the last: down, and out
 *  of its front face) and its center
 *  @param mesh Mesh
 *  @param polygon Polygon
 *  @param axes Output: to the right, down, out (unit vectors, at right angles)
 *  @param center Output
 */
static void                                 jo_bump_polygon_axes(const jo_3d_mesh * const mesh, const int polygon, jo_fixed axes[3][3],
                                                                 jo_fixed center[3])
{
    jo_vector_fixed                         p[4];
    jo_vector_fixed                         right;
    jo_vector_fixed                         down;
    jo_vector_fixed                         out;
    jo_vector_fixed                         v;
    int                                     i;

    for (JO_ZERO(i); i < 4; ++i)
        jo_bump_point(mesh, polygon, i, &p[i]);
    v.x = p[1].x - p[0].x;
    v.y = p[1].y - p[0].y;
    v.z = p[1].z - p[0].z;
    jo_vector_fixed_normalize(&v, &right);
    v.x = p[3].x - p[0].x;
    v.y = p[3].y - p[0].y;
    v.z = p[3].z - p[0].z;
    jo_vector_fixed_normalize(&v, &down);
    // (out: down x right, the front of a quad turned clockwise (Y down); down again at right angles: right x out)
    jo_vector_fixed_cross(&down, &right, &v);
    jo_vector_fixed_normalize(&v, &out);
    jo_vector_fixed_cross(&right, &out, &down);
    axes[0][0] = right.x;
    axes[0][1] = right.y;
    axes[0][2] = right.z;
    axes[1][0] = down.x;
    axes[1][1] = down.y;
    axes[1][2] = down.z;
    axes[2][0] = out.x;
    axes[2][1] = out.y;
    axes[2][2] = out.z;
    center[0] = JO_DIV_BY_4(p[0].x + p[1].x + p[2].x + p[3].x);
    center[1] = JO_DIV_BY_4(p[0].y + p[1].y + p[2].y + p[3].y);
    center[2] = JO_DIV_BY_4(p[0].z + p[1].z + p[2].z + p[3].z);
}

bool                                        jo_bump_mesh_create(jo_bump_mesh * const bump, jo_3d_mesh * const mesh, const jo_bump_material * const material)
{
    jo_3d_polygon_attribute                 *attribute;
    jo_palette                              palette;
    unsigned short                          mode;
    int                                     count;
    int                                     i;

    bump->mesh = mesh;
    bump->material = material;
    bump->palette_count = 0;
    bump->first_palette = -1;
    count = (int)mesh->data.polygon_count;
    bump->axes = (jo_fixed (*)[3][3])jo_malloc(count * (int)(sizeof(*bump->axes) + sizeof(*bump->centers) +
                                                             material->count * sizeof(*bump->colors)));
    if (bump->axes == JO_NULL)
        return (false);
    bump->centers = (jo_fixed (*)[3])(bump->axes + count);
    bump->colors = (unsigned short *)(bump->centers + count);
    if (!__jo_bump_vblank_added)
    {
        jo_core_add_vblank_callback(jo_bump_vblank);
        __jo_bump_vblank_added = true;
    }
    // (the palettes one after the other: the bank of the polygon i is the palette first + i / 4)
    for (JO_ZERO(i); i < count; i += JO_BUMP_PALETTE_COLORS / material->bank_colors)
    {
        jo_create_palette(&palette);
        if (palette.data == JO_NULL)
        {
            jo_bump_mesh_free(bump);
            return (false);
        }
        if (bump->first_palette < 0)
            bump->first_palette = palette.id;
        ++bump->palette_count;
    }
    mode = material->bank_colors == JO_BUMP_SMALL_BANK_COLORS ? JO_VDP1_COLOR_MODE_64_BANK : JO_VDP1_COLOR_MODE_128_BANK;
    for (JO_ZERO(i); i < count; ++i)
    {
        jo_bump_polygon_axes(mesh, i, bump->axes[i], bump->centers[i]);
        jo_3d_set_mesh_polygon_texture(mesh, material->sprite_id, (unsigned int)i);
        attribute = &mesh->data.attributes[i];
        attribute->draw_mode = (unsigned short)((attribute->draw_mode & ~JO_VDP1_COLOR_MODE_MASK) | mode);
        attribute->color = (unsigned short)(bump->first_palette * JO_BUMP_PALETTE_COLORS + i * material->bank_colors);
        JO_REMOVE_FLAG(attribute->sort, JO_3D_USE_LIGHT);
    }
    return (true);
}

void                                        jo_bump_mesh_free(jo_bump_mesh * const bump)
{
    // (its colors may wait for the VBLANK: the meshes lit in this frame are lit again in the next one)
    JO_ZERO(__jo_bump_lit_count);
    if (bump->axes != JO_NULL)
        jo_free(bump->axes);
    bump->axes = JO_NULL;
    bump->centers = JO_NULL;
    bump->colors = JO_NULL;
}

/** @brief A vector in the axes of a polygon, in Q14
 *  @param axes Axes of the polygon
 *  @param v Vector (unit)
 *  @param out Output
 */
static  __jo_force_inline void              jo_bump_in_polygon(jo_fixed axes[3][3], const jo_vector_fixed * const v, int out[3])
{
    out[0] = jo_fixed_dot(axes[0], (const jo_fixed *)v) >> JO_BUMP_FIXED_TO_NORMAL_SHIFT;
    out[1] = jo_fixed_dot(axes[1], (const jo_fixed *)v) >> JO_BUMP_FIXED_TO_NORMAL_SHIFT;
    out[2] = jo_fixed_dot(axes[2], (const jo_fixed *)v) >> JO_BUMP_FIXED_TO_NORMAL_SHIFT;
}

/** @brief A color component: the material lit, the highlight added */
static  __jo_force_inline int               jo_bump_component(const int material, const int brightness, const int highlight)
{
    return (JO_MIN((int)((unsigned int)(material * brightness) >> JO_BUMP_BRIGHTNESS_SHIFT) + highlight, JO_BUMP_COMPONENT_MAX));
}

/** @brief A product of positive numbers of Q14 back to Q14
 *  @remarks x >> JO_BUMP_NORMAL_SHIFT (x under 2^30): 3 instructions, the signed shift was a call of libgcc
 */
static  __jo_force_inline int               jo_bump_normal_product(const int x)
{
    return ((int)JO_DIV_BY_65536((unsigned int)x << (16 - JO_BUMP_NORMAL_SHIFT)));
}

void                                        jo_bump_mesh_light(const jo_bump_mesh * const bump)
{
    const jo_bump_material                  *material;
    unsigned short                          *colors;
    jo_vector_fixed                         light;
    jo_vector_fixed                         eye;
    jo_vector_fixed                         view;
    jo_vector_fixed                         half;
    int                                     to_light[3];
    int                                     to_half[3];
    int                                     terminator;
    int                                     diffuse;
    int                                     specular;
    int                                     d;
    int                                     s;
    int                                     brightness;
    int                                     highlight;
    int                                     polygon;
    int                                     count;
    int                                     i;
    int                                     k;

    if (bump->axes == JO_NULL)
        return;
    material = bump->material;
    jo_3d_get_light_and_eye_in_object(&light, &eye);
    count = (int)bump->mesh->data.polygon_count;
    for (JO_ZERO(polygon); polygon < count; ++polygon)
    {
        jo_bump_in_polygon(bump->axes[polygon], &light, to_light);
        // (the polygon turned away from the light: the ambient light only; near its edge the light fades out)
        terminator = JO_MIN(JO_MAX(to_light[2], 0) << JO_BUMP_TERMINATOR_SHIFT, JO_BUMP_NORMAL_ONE);
        diffuse = jo_bump_normal_product(__jo_bump_diffuse * terminator);
        specular = jo_bump_normal_product(__jo_bump_specular * terminator);
        // (the highlight: the half vector between the light and the camera)
        view.x = eye.x - bump->centers[polygon][0];
        view.y = eye.y - bump->centers[polygon][1];
        view.z = eye.z - bump->centers[polygon][2];
        jo_vector_fixed_normalize(&view, &view);
        half.x = light.x + view.x;
        half.y = light.y + view.y;
        half.z = light.z + view.z;
        jo_vector_fixed_normalize(&half, &half);
        jo_bump_in_polygon(bump->axes[polygon], &half, to_half);
        colors = bump->colors + polygon * material->count;
        for (JO_ZERO(i); i < material->count; ++i)
        {
            const short *n = material->normal[i];

            d = n[0] * to_light[0] + n[1] * to_light[1] + n[2] * to_light[2];
            s = n[0] * to_half[0] + n[1] * to_half[1] + n[2] * to_half[2];
            d = jo_bump_normal_product(JO_MAX(d, 0));
            s = jo_bump_normal_product(JO_MAX(s, 0));
            for (k = __jo_bump_shininess; k > 0; --k)
                s = jo_bump_normal_product(s * s);
            brightness = __jo_bump_ambient + jo_bump_normal_product(diffuse * d);
            highlight = jo_bump_normal_product(specular * s);
            colors[i] = JO_COLOR_RGB(jo_bump_component(material->color[i][0], brightness, highlight),
                                     jo_bump_component(material->color[i][1], brightness, highlight),
                                     jo_bump_component(material->color[i][2], brightness, highlight));
        }
    }
    // (the colors are written at the VBLANK, see __jo_bump_lit; a mesh lit twice in a frame waits once)
    count = __jo_bump_lit_count;
    if (count >= JO_BUMP_LIT_MAX)
    {
        jo_bump_write_colors(bump);
        return;
    }
    for (JO_ZERO(i); i < count; ++i)
        if (__jo_bump_lit[i] == bump)
            return;
    __jo_bump_lit[count] = bump;
    __jo_bump_lit_count = count + 1;
}

#endif /* !JO_COMPILE_WITH_3D_SUPPORT */

/*
** END OF FILE
*/
