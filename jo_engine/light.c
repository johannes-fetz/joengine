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
** Point lights: see jo/light.h
*/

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
#include "jo/math.h"
#include "jo/list.h"
#include "jo/3d.h"
#include "jo/light.h"
#include "internal/3d.h"

#ifdef JO_COMPILE_WITH_3D_SUPPORT

/** @brief The gouraud of a corner that keeps the color of its polygon (16 on each channel) */
#define JO_POINT_LIGHT_NEUTRAL              (0x8000 | (16 << 10) | (16 << 5) | 16)
/** @brief The gouraud the VDP1 adds to a texel: texel + gouraud - 16, not saturated (over 31: it wraps, dark) */
#define JO_POINT_LIGHT_GOURAUD_TOP          (16 + 31)
/** @brief The cells of the grid of the polygons of a mesh (see jo_point_light_grid): at least this size (world units)... */
#define JO_POINT_LIGHT_CELL                 (256)
/** @brief ...and at most this many on a side (a bigger mesh: bigger cells) */
#define JO_POINT_LIGHT_GRID_SIDE            (32)
/** @brief The brightest texels of the textures read (an RGB texture is read once, see jo_point_light_brightest()) */
#define JO_POINT_LIGHT_TEXTURE_CACHE        (16)
/** @brief The light of a face lit at a grazing angle (x 256: 0.15): a little light on the floor along a wall */
#define JO_POINT_LIGHT_GRAZING              (38)
/** @brief The part of the half angle of a spot where its light fades to its edge (x 256: its outer quarter, see
 *  jo_3d_point_light_set_spot_fade()) */
#define JO_POINT_LIGHT_SPOT_FADE            (64)
#define JO_POINT_LIGHT_SPOT_FADE_ALL        (256)
/** @brief The light stops at this many radiuses */
#define JO_POINT_LIGHT_RANGE                (4)
/** @brief The corners nearer than this to a light are not in its shadow (world units): the model of its lamp */
#define JO_POINT_LIGHT_LAMP_SIZE            (12)
/** @brief Soft shadows: the light comes from 5 points (the light and 4 points around it at this distance, world units):
 *  a corner sees some of them at the edge of a shadow (a shadow made of whole quads showed their edges) */
#define JO_POINT_LIGHT_SOFT_SIZE            (28)
#define JO_POINT_LIGHT_SOFT_RAYS            (5)
/** @brief The rays of the shadows (JO_POINT_LIGHT_SOFT_RAYS, 1 for jo_3d_point_lights_sample(): each frame) */
static int                          __jo_point_light_rays = JO_POINT_LIGHT_SOFT_RAYS;

/** @brief A polygon lit by at least one light: its gouraud table, its mesh, its colors as read, the sum of the lights
 *  (gouraud units x 65536 for each component, the lights at the intensity applied to its mesh, see jo_point_light.applied:
 *  the light of a light is linear in its intensity, its change is added exactly) */
typedef struct
{
    unsigned short                  table;
    unsigned char                   mesh;
    jo_color                        colors[4];
    unsigned char                   top[3];         // The highest gouraud of each channel (red, green, blue): its brightest texel to 31
    int                             sum[4][3];
}                                   jo_point_light_polygon;

/** @brief A polygon of a mesh lit by the lights, computed once (the meshes don't move): its bounding sphere, its normal */
typedef struct
{
    short                           center[3];      // World units (the integer part of a jo_fixed: 16 bits)
    short                           radius;         // World units (0: a polygon the lights don't shade)
    short                           normal[3];      // Unit vector x 256
}                                   jo_point_light_shape;

/** @brief The polygons of a mesh in a grid on the ground (x, z: their middle): a light reads only the cells in its reach */
typedef struct
{
    int                             x0;             // The corner of the grid (world units)
    int                             z0;
    int                             cell;           // The side of a cell (world units)
    int                             nx;             // Cells along x, along z
    int                             nz;
    int                             radius;         // The biggest sphere of a polygon (world units)
    unsigned short                  *start;         // The first polygon of each cell in polygons (nx x nz + 1)
    unsigned short                  *polygons;      // The polygons, cell by cell
}                                   jo_point_light_grid;

/** @brief The light of a light on a polygon (gouraud units x 64 at the intensity 256, color white) */
typedef struct
{
    unsigned short                  polygon;        // Index in __jo_point_light_polygons
    unsigned short                  gain[4];
}                                   jo_point_light_entry;

typedef struct
{
    bool                            used;
    bool                            enabled;
    bool                            computed;       // The entries are up to date with the position
    bool                            partial;        // Without shadows: meshes in its reach skipped (not seen), computed when seen
    jo_pos3D_fixed                  position;
    int                             r;
    int                             g;
    int                             b;
    int                             radius;
    int                             strength;
    int                             intensity;
    bool                            spot;           // A cone (else all around)
    bool                            shadows;        // The walls stop its light (see jo_3d_point_lights_set_occlusion())
    bool                            unsampled;      // Not seen by jo_3d_point_lights_sample() (see jo_3d_point_light_set_sampled())
    int                             direction[3];   // Of the cone (unit vector x 256)
    int                             cos_inner;      // Cosine of the half angle of the full light, of the cone (x 256)
    int                             spot_fade;      // The part of the half angle where it fades (x 256, see jo_3d_point_light_set_spot_fade())
    int                             cos_outer;
    int                             grazing;        // The least facing of a face it lights (x 256, see jo_3d_point_light_set_grazing())
    int                             grazing_cut;    // A face turned less than this to it is not lit (x 256)
    int                             tan_outer;      // Tangent of the half angle of the cone (x 256)
    int                             sec_outer;      // 1 / cosine of the half angle of the cone (x 256)
    jo_point_light_entry            *entries;       // By mesh (see mesh_first)
    int                             entry_count;
    int                             entry_capacity; // Entries allocated (kept: a light that moves is computed at each frame)
    unsigned short                  mesh_first[JO_MAX_POINT_LIGHT_MESHES];      // The entries of each mesh
    unsigned short                  mesh_entries[JO_MAX_POINT_LIGHT_MESHES];
    short                           applied[JO_MAX_POINT_LIGHT_MESHES];         // Intensity in the sums of the polygons of each mesh
}                                   jo_point_light;

static jo_point_light               __jo_point_lights[JO_MAX_POINT_LIGHTS];
static const jo_3d_mesh             *__jo_point_light_meshes[JO_MAX_POINT_LIGHT_MESHES];
/** @brief Bounding spheres of the meshes (world units): the meshes far from a light are not checked */
static jo_pos3D_fixed               __jo_point_light_mesh_center[JO_MAX_POINT_LIGHT_MESHES];
static int                          __jo_point_light_mesh_radius[JO_MAX_POINT_LIGHT_MESHES];
static jo_point_light_shape         *__jo_point_light_shapes[JO_MAX_POINT_LIGHT_MESHES];
/** @brief The light at each point of a mesh in the compute of a light (see jo_point_light_compute()): a point is shared by
 *  about 4 polygons, its light is computed once */
static int                          *__jo_point_light_point_reach = JO_NULL;
/** @brief The compute that set the light of each point (x 2, + 1: in the lamp of the light) */
static unsigned short               *__jo_point_light_point_stamp = JO_NULL;
/** @brief The way from the light to each point in the same compute (x, y, z, its length: world units) */
static short                        (*__jo_point_light_point_way)[4] = JO_NULL;
/** @brief The points of the biggest mesh: the 3 arrays above are used for one mesh at a time, shared by all of them */
static int                          __jo_point_light_point_capacity = 0;
static unsigned short               __jo_point_light_compute_stamp = 0;
static jo_point_light_grid          __jo_point_light_grids[JO_MAX_POINT_LIGHT_MESHES];
/** @brief The first polygon of each mesh in __jo_point_light_polygon_of (index of its polygon, 0xffff: not lit yet) */
static unsigned short               *__jo_point_light_polygon_of[JO_MAX_POINT_LIGHT_MESHES];
static int                          __jo_point_light_mesh_count = 0;
/** @brief The meshes seen (see jo_3d_point_lights_set_mesh_seen()): the light of the others is applied when they are seen */
static bool                         __jo_point_light_mesh_seen[JO_MAX_POINT_LIGHT_MESHES];
/** @brief The gouraud tables of each mesh (one block: its first table, their number), a copy in the work RAM written by
 *  the CPU and copied into the VRAM by the DMA controller (the CPU waits a long time for the VRAM while the VDP1 draws),
 *  the tables changed in this update (from dirty_first to dirty_last) */
static unsigned short               __jo_point_light_mesh_table_first[JO_MAX_POINT_LIGHT_MESHES];
static unsigned short               __jo_point_light_mesh_table_count[JO_MAX_POINT_LIGHT_MESHES];
static jo_color                     *__jo_point_light_mesh_tables[JO_MAX_POINT_LIGHT_MESHES];
static int                          __jo_point_light_mesh_dirty_first[JO_MAX_POINT_LIGHT_MESHES];
static int                          __jo_point_light_mesh_dirty_last[JO_MAX_POINT_LIGHT_MESHES];
/** @brief The second copy of the tables of each mesh in the VRAM (0: none, out of memory), the tables changed in the last
 *  update (the copy written now missed them), the copy of this frame (0: the first one, 1: the second one). The VDP1 draws
 *  a frame while the CPU makes the next one: written in place, the tables of a light that moves changed while it drew
 *  them, the polygons drawn before and after the copy had different lights on their common edges (hard lines on a
 *  ground in the headlights of a car) */
static unsigned short               __jo_point_light_mesh_table_second[JO_MAX_POINT_LIGHT_MESHES];
static int                          __jo_point_light_mesh_last_first[JO_MAX_POINT_LIGHT_MESHES];
static int                          __jo_point_light_mesh_last_last[JO_MAX_POINT_LIGHT_MESHES];
static int                          __jo_point_light_frame_copy = 0;
static jo_point_light_polygon       *__jo_point_light_polygons = JO_NULL;
static int                          __jo_point_light_polygon_count = 0;
static int                          __jo_point_light_polygon_capacity = 0;
static bool                         (*__jo_point_light_hit)(const jo_pos3D_fixed * const, const jo_pos3D_fixed * const, const jo_fixed) = JO_NULL;
static bool                         __jo_point_lights_on = true;
static unsigned short               __jo_point_light_texture_address[JO_POINT_LIGHT_TEXTURE_CACHE];
static unsigned char                __jo_point_light_texture_brightest[JO_POINT_LIGHT_TEXTURE_CACHE][3];
static int                          __jo_point_light_texture_next = 0;

/** @brief Cache of the light of jo_3d_point_lights_sample() (before the intensity: the rays of the shadows are costly; an
 *  object that doesn't move gets it again): direct mapped, emptied when a light or a mesh changes */
#define JO_POINT_LIGHT_SAMPLE_CACHE         (128)
typedef struct
{
    unsigned int                    generation;     // __jo_point_light_generation when computed (0: empty)
    int                             light;
    jo_pos3D_fixed                  position;
    int                             gain;
    unsigned char                   recent;         // In the first entry of an index: the entry used last (0 or 1)
}                                   jo_point_light_sample_entry;
static jo_point_light_sample_entry  __jo_point_light_samples[JO_POINT_LIGHT_SAMPLE_CACHE];
static unsigned int                 __jo_point_light_generation = 1;

/** @brief Check if an entry of the cache of jo_3d_point_lights_sample() has the light of a place */
static  __jo_force_inline bool      jo_point_light_sample_hit(const jo_point_light_sample_entry * const e, const int light,
                                                              const jo_pos3D_fixed * const position)
{
    return (e->generation == __jo_point_light_generation && e->light == light && e->position.x == position->x &&
            e->position.y == position->y && e->position.z == position->z);
}

/** @brief The lights or the meshes changed: the cache of jo_3d_point_lights_sample() is not valid anymore */
static  __jo_force_inline void      jo_point_light_changed(void)
{
    ++__jo_point_light_generation;
}

/** @brief Intensity of a light now (0: off) */
static int                          jo_point_light_intensity(const jo_point_light * const l)
{
    return (__jo_point_lights_on && l->used && l->enabled ? l->intensity : 0);
}

/** @brief Write the colors of a polygon (its colors plus its lights) in the copy of the tables of its mesh */
static void                         jo_point_light_write_polygon(const jo_point_light_polygon * const p)
{
    jo_color                        *table;
    int                             index;
    int                             j;
    int                             c;
    int                             r;
    int                             g;
    int                             b;

    index = p->table - __jo_point_light_mesh_table_first[p->mesh];
    table = &__jo_point_light_mesh_tables[p->mesh][index * 4];
    for (j = 0; j < 4; ++j)
    {
        c = p->colors[j];
        // (the sums are positive: logical shifts)
        r = (c & 31) + (int)((unsigned int)p->sum[j][0] >> 16);
        g = ((c >> 5) & 31) + (int)((unsigned int)p->sum[j][1] >> 16);
        b = ((c >> 10) & 31) + (int)((unsigned int)p->sum[j][2] >> 16);
        table[j] = (jo_color)(0x8000 | (JO_MIN(b, p->top[2]) << 10) | (JO_MIN(g, p->top[1]) << 5) | JO_MIN(r, p->top[0]));
    }
    if (index < __jo_point_light_mesh_dirty_first[p->mesh])
        __jo_point_light_mesh_dirty_first[p->mesh] = index;
    if (index > __jo_point_light_mesh_dirty_last[p->mesh])
        __jo_point_light_mesh_dirty_last[p->mesh] = index;
}

/** @brief The light of a light on the polygons of a mesh at another intensity: the difference is added to their sums (the
 *  light of a corner is the gain x the color / 64 (rounded down) x the intensity: linear in the intensity, the sums stay
 *  exact)
 *  @param l Light
 *  @param m Mesh
 *  @param intensity Intensity (0: its light is removed)
 */
static void                         jo_point_light_apply(jo_point_light * const l, const int m, const int intensity)
{
    jo_point_light_polygon          *p;
    const jo_point_light_entry      *e;
    int                             before;
    int                             i;
    int                             j;
    int                             delta;
    unsigned int                    gain;
    unsigned int                    r;
    unsigned int                    g;
    unsigned int                    b;

    before = l->applied[m];
    if (before == intensity)
        return;
    l->applied[m] = (short)intensity;
    delta = intensity - before;
    r = (unsigned int)l->r;
    g = (unsigned int)l->g;
    b = (unsigned int)l->b;
    for (i = 0, e = &l->entries[l->mesh_first[m]]; i < l->mesh_entries[m]; ++i, ++e)
    {
        p = &__jo_point_light_polygons[e->polygon];
        for (j = 0; j < 4; ++j)
        {
            // (gain: gouraud units x 64 at the intensity 256; x the color / 64, x the intensity: gouraud units x 65536.
            // A logical shift: an arithmetic shift is a call of the library)
            gain = e->gain[j];
            p->sum[j][0] += (int)((gain * r) >> 6) * delta;
            p->sum[j][1] += (int)((gain * g) >> 6) * delta;
            p->sum[j][2] += (int)((gain * b) >> 6) * delta;
        }
        jo_point_light_write_polygon(p);
    }
}

/** @brief Remove the light of a light from all the meshes (before its color or its light on the polygons change) */
static void                         jo_point_light_remove(jo_point_light * const l)
{
    int                             m;

    if (l->entries == JO_NULL)
        return;
    for (m = 0; m < __jo_point_light_mesh_count; ++m)
        jo_point_light_apply(l, m, 0);
}

int                                 jo_3d_point_light_add(const jo_pos3D_fixed * const position, const unsigned char r, const unsigned char g,
                                                          const unsigned char b, const int radius, const int strength)
{
    int                             k;
    jo_point_light                  *l;

    for (k = 0, l = __jo_point_lights; k < JO_MAX_POINT_LIGHTS; ++k, ++l)
        if (!l->used)
        {
            jo_memset(l, 0, sizeof(*l));
            l->used = true;
            l->enabled = true;
            l->position = *position;
            l->r = r;
            l->g = g;
            l->b = b;
            l->radius = JO_MAX(radius, 1);
            l->strength = strength;
            l->intensity = 256;
            l->shadows = true;
            l->grazing = JO_POINT_LIGHT_GRAZING;
            l->spot_fade = JO_POINT_LIGHT_SPOT_FADE;
            jo_point_light_changed();
            return (k);
        }
    return (-1);
}

static jo_point_light               *jo_point_light_get(const int id)
{
    if (id < 0 || id >= JO_MAX_POINT_LIGHTS || !__jo_point_lights[id].used)
        return (JO_NULL);
    return (&__jo_point_lights[id]);
}

void                                jo_3d_point_light_set_intensity(const int id, const int intensity)
{
    jo_point_light                  *l;

    if ((l = jo_point_light_get(id)) == JO_NULL || l->intensity == intensity)
        return;
    l->intensity = JO_MAX(0, JO_MIN(intensity, 256));
}

void                                jo_3d_point_light_set_color(const int id, const unsigned char r, const unsigned char g, const unsigned char b)
{
    jo_point_light                  *l;

    if ((l = jo_point_light_get(id)) == JO_NULL || (l->r == r && l->g == g && l->b == b))
        return;
    // (the light with the old color is removed: the update adds it with the new one)
    jo_point_light_remove(l);
    l->r = r;
    l->g = g;
    l->b = b;
}

void                                jo_3d_point_light_set_position(const int id, const jo_pos3D_fixed * const position)
{
    jo_point_light                  *l;

    if ((l = jo_point_light_get(id)) == JO_NULL)
        return;
    l->position = *position;
    l->computed = false;
    jo_point_light_changed();
}

void                                jo_3d_point_light_set_spot(const int id, const jo_pos3D_fixed * const direction, const int angle)
{
    jo_point_light                  *l;
    int                             half;

    if ((l = jo_point_light_get(id)) == JO_NULL)
        return;
    l->spot = direction != JO_NULL && angle > 0 && angle < 180;
    if (l->spot)
    {
        l->direction[0] = direction->x >> 8;
        l->direction[1] = direction->y >> 8;
        l->direction[2] = direction->z >> 8;
        half = angle / 2;
        l->cos_outer = jo_fixed2int(jo_cos(half) * 256);
        l->tan_outer = jo_fixed2int(jo_fixed_div(jo_sin(half), jo_cos(half)) * 256);
        l->sec_outer = jo_fixed2int(jo_fixed_div(JO_FIXED_1, jo_cos(half)) * 256);
        l->cos_inner = jo_fixed2int(jo_cos(half * (JO_POINT_LIGHT_SPOT_FADE_ALL - l->spot_fade) / JO_POINT_LIGHT_SPOT_FADE_ALL) * 256);
        if (l->cos_inner <= l->cos_outer)
            l->cos_inner = l->cos_outer + 1;
    }
    l->computed = false;
    jo_point_light_changed();
}

void                                jo_3d_point_light_set_spot_fade(const int id, const int fade)
{
    jo_point_light                  *l;

    if ((l = jo_point_light_get(id)) == JO_NULL)
        return;
    l->spot_fade = JO_CLAMP(fade, 1, JO_POINT_LIGHT_SPOT_FADE_ALL);
}

void                                jo_3d_point_light_set_grazing(const int id, const int light, const int cut)
{
    jo_point_light                  *l;

    if ((l = jo_point_light_get(id)) == JO_NULL)
        return;
    l->grazing = JO_CLAMP(light, 0, 256);
    l->grazing_cut = JO_CLAMP(cut, 0, 256);
    l->computed = false;
    jo_point_light_changed();
}

void                                jo_3d_point_light_set_shadows(const int id, const bool shadows)
{
    jo_point_light                  *l;

    if ((l = jo_point_light_get(id)) == JO_NULL || l->shadows == shadows)
        return;
    l->shadows = shadows;
    l->computed = false;
    jo_point_light_changed();
}

void                                jo_3d_point_light_set_sampled(const int id, const bool sampled)
{
    jo_point_light                  *l;

    if ((l = jo_point_light_get(id)) == JO_NULL)
        return;
    l->unsampled = !sampled;
    jo_point_light_changed();
}

void                                jo_3d_point_light_enable(const int id, const bool enabled)
{
    jo_point_light                  *l;

    if ((l = jo_point_light_get(id)) == JO_NULL || l->enabled == enabled)
        return;
    l->enabled = enabled;
}

void                                jo_3d_point_lights_enable(const bool enabled)
{
    if (__jo_point_lights_on == enabled)
        return;
    __jo_point_lights_on = enabled;
}

void                                jo_3d_point_lights_set_occlusion(bool (*hit)(const jo_pos3D_fixed * const origin, const jo_pos3D_fixed * const dir,
                                                                                 const jo_fixed max_t))
{
    int                             k;

    __jo_point_light_hit = hit;
    jo_point_light_changed();
    for (k = 0; k < JO_MAX_POINT_LIGHTS; ++k)
        __jo_point_lights[k].computed = false;
}

static void                         jo_point_light_normal(const jo_pos3D_fixed * const a, const jo_pos3D_fixed * const b,
                                                          const jo_pos3D_fixed * const c, int * const n);

/** @brief A polygon the lights can shade: gouraud on, or off but on colors the VDP1 shades (the loader of the models takes
 *  the gouraud off a polygon whose 4 corners have the same color: its color or its color table has it, see model.c) */
static bool                         jo_point_light_shaded(const jo_3d_polygon_attribute * const a)
{
    int                             mode;
    int                             calc;

    if ((a->draw_mode & JO_VDP1_COLOR_CALC_GOURAUD) && a->gouraud_table != 0)
        return (true);
    mode = a->draw_mode & JO_VDP1_COLOR_MODE_MASK;
    calc = a->draw_mode & JO_VDP1_COLOR_CALC_MASK;
    return ((mode == JO_VDP1_COLOR_MODE_RGB || mode == JO_VDP1_COLOR_MODE_16_LOOKUP) &&
            (calc == JO_VDP1_COLOR_CALC_REPLACE || calc == JO_VDP1_COLOR_CALC_HALF_TRANSPARENT));
}

/** @brief A gouraud table per polygon of a mesh (see jo_3d_point_lights_add_mesh()): the polygons that share a table get
 *  one each, the polygons without gouraud get one too (neutral: their color as it is)
 *  @return false if out of memory
 */
static bool                         jo_point_light_own_tables(jo_3d_mesh * const mesh)
{
    jo_3d_polygon_attribute         *a;
    unsigned char                   *seen;
    jo_color                        *colors;
    int                             first;
    int                             last;
    int                             used;
    int                             j;
    int                             k;
    bool                            shared;
    unsigned short                  base;

    first = 0xffff;
    last = -1;
    used = 0;
    shared = false;
    for (k = 0, a = mesh->data.attributes; k < (int)mesh->data.polygon_count; ++k, ++a)
    {
        if (!jo_point_light_shaded(a))
            continue;
        ++used;
        if (!(a->draw_mode & JO_VDP1_COLOR_CALC_GOURAUD) || a->gouraud_table == 0)
        {
            shared = true;
            continue;
        }
        first = JO_MIN(first, (int)a->gouraud_table);
        last = JO_MAX(last, (int)a->gouraud_table);
    }
    if (used == 0)
        return (true);
    // (more polygons than tables: shared, else a table seen twice)
    shared = shared || used > last - first + 1;
    if (!shared)
    {
        seen = (unsigned char *)jo_malloc(last - first + 1);
        if (seen == JO_NULL)
            return (false);
        jo_memset(seen, 0, last - first + 1);
        for (k = 0, a = mesh->data.attributes; k < (int)mesh->data.polygon_count && !shared; ++k, ++a)
        {
            if (!jo_point_light_shaded(a))
                continue;
            shared = seen[a->gouraud_table - first] != 0;
            seen[a->gouraud_table - first] = 1;
        }
        jo_free(seen);
    }
    if (!shared)
        return (true);
    // The colors of the table of each polygon, in a new block (an odd count: 2 tables per line of the sprite)
    colors = (jo_color *)jo_malloc(((used + 1) & ~1) * 4 * (int)sizeof(jo_color));
    if (colors == JO_NULL)
        return (false);
    for (k = 0, j = 0, a = mesh->data.attributes; k < (int)mesh->data.polygon_count; ++k, ++a)
    {
        if (!jo_point_light_shaded(a))
            continue;
        if ((a->draw_mode & JO_VDP1_COLOR_CALC_GOURAUD) && a->gouraud_table != 0)
            jo_memcpy(&colors[4 * j], (const void *)(JO_VDP1_VRAM + JO_MULT_BY_8(a->gouraud_table)), 4 * sizeof(jo_color));
        else
            colors[4 * j] = colors[4 * j + 1] = colors[4 * j + 2] = colors[4 * j + 3] = JO_POINT_LIGHT_NEUTRAL;
        ++j;
    }
    if (used & 1)
        jo_memset(&colors[4 * used], 0, 4 * sizeof(jo_color));
    base = jo_3d_add_gouraud_tables(colors, (unsigned int)used);
    jo_free(colors);
    if (base == 0)
        return (false);
    for (k = 0, j = 0, a = mesh->data.attributes; k < (int)mesh->data.polygon_count; ++k, ++a)
        if (jo_point_light_shaded(a))
        {
            a->gouraud_table = (unsigned short)(base + j++);
            a->draw_mode |= JO_VDP1_COLOR_CALC_GOURAUD;
        }
    __jo_3d_forget_tint(&mesh->data);
    return (true);
}

/** @brief The brightest texel of a polygon on each channel (5 bits): the gouraud added to it stays at most 31 (see
 *  JO_POINT_LIGHT_GOURAUD_TOP). An RGB texture is read once (a cache of the last ones read) */
static void                         jo_point_light_brightest(const jo_3d_polygon_attribute * const a, unsigned char * const brightest)
{
    const unsigned short            *texel;
    unsigned short                  address;
    int                             count;
    int                             k;
    int                             c;

    brightest[0] = brightest[1] = brightest[2] = 0;
    if (!(a->sort & JO_3D_USE_TEXTURE))
    {
        brightest[0] = (unsigned char)(a->color & 31);
        brightest[1] = (unsigned char)((a->color >> 5) & 31);
        brightest[2] = (unsigned char)((a->color >> 10) & 31);
        return;
    }
    if ((a->draw_mode & JO_VDP1_COLOR_MODE_MASK) == JO_VDP1_COLOR_MODE_16_LOOKUP)
    {
        address = a->color;
        count = 16;
    }
    else
    {
        address = __jo_sprite_def[a->texture_id].adr;
        count = __jo_sprite_def[a->texture_id].width * __jo_sprite_def[a->texture_id].height;
    }
    for (k = 0; k < JO_POINT_LIGHT_TEXTURE_CACHE; ++k)
        if (__jo_point_light_texture_address[k] == address)
        {
            jo_memcpy(brightest, __jo_point_light_texture_brightest[k], 3);
            return;
        }
    texel = (const unsigned short *)(JO_VDP1_VRAM + JO_MULT_BY_8(address));
    for (k = 0; k < count; ++k)
    {
        c = texel[k];
        // (0: a transparent texel)
        if (c == 0)
            continue;
        brightest[0] = (unsigned char)JO_MAX(brightest[0], c & 31);
        brightest[1] = (unsigned char)JO_MAX(brightest[1], (c >> 5) & 31);
        brightest[2] = (unsigned char)JO_MAX(brightest[2], (c >> 10) & 31);
    }
    k = __jo_point_light_texture_next;
    __jo_point_light_texture_next = (k + 1) % JO_POINT_LIGHT_TEXTURE_CACHE;
    __jo_point_light_texture_address[k] = address;
    jo_memcpy(__jo_point_light_texture_brightest[k], brightest, 3);
}

/** @brief Free the arrays of the points shared by the meshes (see __jo_point_light_point_capacity) */
static void                         jo_point_light_free_points(void)
{
    if (__jo_point_light_point_reach != JO_NULL)
        jo_free(__jo_point_light_point_reach);
    if (__jo_point_light_point_stamp != JO_NULL)
        jo_free(__jo_point_light_point_stamp);
    if (__jo_point_light_point_way != JO_NULL)
        jo_free(__jo_point_light_point_way);
    __jo_point_light_point_reach = JO_NULL;
    __jo_point_light_point_stamp = JO_NULL;
    __jo_point_light_point_way = JO_NULL;
    JO_ZERO(__jo_point_light_point_capacity);
}

/** @brief The arrays of the points shared by the meshes big enough for a mesh of count points
 *  @return false if out of memory
 */
static bool                         jo_point_light_reserve_points(const int count)
{
    if (count <= __jo_point_light_point_capacity)
        return (true);
    jo_point_light_free_points();
    __jo_point_light_point_reach = (int *)jo_malloc(count * (int)sizeof(int));
    __jo_point_light_point_stamp = (unsigned short *)jo_malloc(count * (int)sizeof(unsigned short));
    __jo_point_light_point_way = (short (*)[4])jo_malloc(count * (int)sizeof(short[4]));
    if (__jo_point_light_point_reach == JO_NULL || __jo_point_light_point_stamp == JO_NULL || __jo_point_light_point_way == JO_NULL)
    {
        jo_point_light_free_points();
        return (false);
    }
    jo_memset(__jo_point_light_point_stamp, 0, count * (int)sizeof(unsigned short));
    __jo_point_light_point_capacity = count;
    return (true);
}

/** @brief Free the spheres and the grid of a mesh (see jo_point_light_make_shapes()) */
static void                         jo_point_light_free_shapes(const int m)
{
    if (__jo_point_light_shapes[m] != JO_NULL)
        jo_free(__jo_point_light_shapes[m]);
    if (__jo_point_light_grids[m].start != JO_NULL)
        jo_free(__jo_point_light_grids[m].start);
    if (__jo_point_light_grids[m].polygons != JO_NULL)
        jo_free(__jo_point_light_grids[m].polygons);
    __jo_point_light_shapes[m] = JO_NULL;
    __jo_point_light_grids[m].start = JO_NULL;
    __jo_point_light_grids[m].polygons = JO_NULL;
}

/** @brief The cell of the grid of a mesh at a place on the ground, clamped to the grid
 *  @param grid Grid
 *  @param x World units
 *  @param z World units
 *  @param cx Output: column
 *  @param cz Output: row
 */
static void                         jo_point_light_cell_of(const jo_point_light_grid * const grid, const int x, const int z,
                                                           int * const cx, int * const cz)
{
    *cx = JO_MAX(0, JO_MIN(grid->nx - 1, jo_int_div(x - grid->x0, grid->cell)));
    *cz = JO_MAX(0, JO_MIN(grid->nz - 1, jo_int_div(z - grid->z0, grid->cell)));
}

/** @brief The grid of the polygons of a mesh (see jo_point_light_grid), from their spheres
 *  @return false if out of memory
 */
static bool                         jo_point_light_make_grid(const int m, const int count)
{
    jo_point_light_grid             *grid;
    const jo_point_light_shape      *shape;
    int                             x1;
    int                             z1;
    int                             cells;
    int                             cx;
    int                             cz;
    int                             k;

    grid = &__jo_point_light_grids[m];
    grid->x0 = grid->z0 = 0x7fffffff;
    x1 = z1 = -0x7fffffff;
    JO_ZERO(grid->radius);
    for (k = 0, shape = __jo_point_light_shapes[m]; k < count; ++k, ++shape)
    {
        if (shape->radius == 0)
            continue;
        grid->x0 = JO_MIN(grid->x0, shape->center[0]);
        grid->z0 = JO_MIN(grid->z0, shape->center[2]);
        x1 = JO_MAX(x1, shape->center[0]);
        z1 = JO_MAX(z1, shape->center[2]);
        grid->radius = JO_MAX(grid->radius, shape->radius);
    }
    if (x1 < grid->x0)
        grid->x0 = grid->z0 = x1 = z1 = 0;
    grid->cell = JO_MAX(JO_POINT_LIGHT_CELL, JO_MAX(x1 - grid->x0, z1 - grid->z0) / JO_POINT_LIGHT_GRID_SIDE + 1);
    grid->nx = (x1 - grid->x0) / grid->cell + 1;
    grid->nz = (z1 - grid->z0) / grid->cell + 1;
    cells = grid->nx * grid->nz;
    grid->start = (unsigned short *)jo_malloc((cells + 1) * (int)sizeof(unsigned short));
    grid->polygons = (unsigned short *)jo_malloc(JO_MAX(count, 1) * (int)sizeof(unsigned short));
    if (grid->start == JO_NULL || grid->polygons == JO_NULL)
        return (false);
    // (a counting sort: the polygons of each cell counted, the starts summed, then the polygons placed)
    jo_memset(grid->start, 0, (cells + 1) * (int)sizeof(unsigned short));
    for (k = 0, shape = __jo_point_light_shapes[m]; k < count; ++k, ++shape)
        if (shape->radius != 0)
        {
            jo_point_light_cell_of(grid, shape->center[0], shape->center[2], &cx, &cz);
            ++grid->start[cz * grid->nx + cx + 1];
        }
    for (k = 0; k < cells; ++k)
        grid->start[k + 1] += grid->start[k];
    for (k = 0, shape = __jo_point_light_shapes[m]; k < count; ++k, ++shape)
        if (shape->radius != 0)
        {
            jo_point_light_cell_of(grid, shape->center[0], shape->center[2], &cx, &cz);
            grid->polygons[grid->start[cz * grid->nx + cx]++] = (unsigned short)k;
        }
    // (the starts moved to the ends: back by one cell)
    for (k = cells; k > 0; --k)
        grid->start[k] = grid->start[k - 1];
    JO_ZERO(grid->start[0]);
    return (true);
}

/** @brief The bounding sphere and the normal of each polygon of a mesh (see jo_point_light_shape): a light that moves at each
 *  frame tests one sphere per polygon, its corners and its normal are not read again
 *  @return false if out of memory
 */
static bool                         jo_point_light_make_shapes(const int m, const jo_3d_mesh * const mesh)
{
    jo_point_light_shape            *shape;
    const jo_pos3D_fixed            *v[4];
    int                             low[3];
    int                             high[3];
    int                             normal[3];
    int                             c;
    int                             k;
    int                             j;
    int                             i;

    if (!jo_point_light_reserve_points((int)mesh->data.point_count))
        return (false);
    __jo_point_light_shapes[m] = (jo_point_light_shape *)jo_malloc((int)mesh->data.polygon_count * (int)sizeof(jo_point_light_shape));
    if (__jo_point_light_shapes[m] == JO_NULL)
        return (false);
    for (k = 0, shape = __jo_point_light_shapes[m]; k < (int)mesh->data.polygon_count; ++k, ++shape)
    {
        JO_ZERO(shape->radius);
        if (!(mesh->data.attributes[k].draw_mode & JO_VDP1_COLOR_CALC_GOURAUD) || mesh->data.attributes[k].gouraud_table == 0)
            continue;
        for (j = 0; j < 4; ++j)
            v[j] = &mesh->data.points[mesh->data.polygons[k].vertices[j]];
        for (i = 0; i < 3; ++i)
        {
            low[i] = high[i] = jo_fixed2int(((const jo_fixed *)v[0])[i]);
            for (j = 1; j < 4; ++j)
            {
                c = jo_fixed2int(((const jo_fixed *)v[j])[i]);
                low[i] = JO_MIN(low[i], c);
                high[i] = JO_MAX(high[i], c);
            }
            shape->center[i] = (short)((low[i] + high[i]) / 2);
        }
        // (half the diagonal of the box, rounded up: the 4 corners are in the sphere)
        shape->radius = (short)jo_sqrt((unsigned int)(JO_SQUARE(high[0] - low[0]) + JO_SQUARE(high[1] - low[1]) +
                                                    JO_SQUARE(high[2] - low[2]))) / 2 + 2;
        jo_point_light_normal(v[0], v[1], v[3], normal);
        shape->normal[0] = (short)normal[0];
        shape->normal[1] = (short)normal[1];
        shape->normal[2] = (short)normal[2];
    }
    if (!jo_point_light_make_grid(m, (int)mesh->data.polygon_count))
    {
        jo_point_light_free_shapes(m);
        return (false);
    }
    return (true);
}

/** @brief The offset to the copy of the tables of this frame of a lit mesh (see __jo_3d_gouraud_frame_offset) */
static unsigned short               jo_point_light_frame_offset(const jo_3d_polygon_data * const pdata)
{
    int                             m;

    if (__jo_point_light_frame_copy == 0)
        return (0);
    for (m = 0; m < __jo_point_light_mesh_count; ++m)
        if (&__jo_point_light_meshes[m]->data == pdata)
            return (__jo_point_light_mesh_table_second[m] == 0 ? 0 :
                    (unsigned short)(__jo_point_light_mesh_table_second[m] - __jo_point_light_mesh_table_first[m]));
    return (0);
}

/** @brief The second copy of the tables of a mesh in the VRAM (see __jo_point_light_mesh_table_second): its tables as they
 *  are now, 0 if out of memory (the mesh keeps one copy)
 */
static unsigned short               jo_point_light_second_tables(const int m)
{
    jo_color                        *colors;
    unsigned short                  second;
    int                             count;

    count = __jo_point_light_mesh_table_count[m];
    if (count == 0)
        return (0);
    // (an odd count: 2 tables per line of the sprite, see jo_point_light_own_tables())
    colors = (jo_color *)jo_malloc(((count + 1) & ~1) * 4 * (int)sizeof(jo_color));
    if (colors == JO_NULL)
        return (0);
    jo_memcpy(colors, __jo_point_light_mesh_tables[m], (unsigned int)(count * 4 * (int)sizeof(jo_color)));
    if (count & 1)
        jo_memset(&colors[4 * count], 0, 4 * sizeof(jo_color));
    second = jo_3d_add_gouraud_tables(colors, (unsigned int)count);
    jo_free(colors);
    return (second);
}

bool                                jo_3d_point_lights_add_mesh(jo_3d_mesh * const mesh)
{
    int                             k;
    int                             m;
    int                             first;
    int                             last;

    if (mesh == JO_NULL || __jo_point_light_mesh_count >= JO_MAX_POINT_LIGHT_MESHES || !jo_point_light_own_tables(mesh))
        return (false);
    __jo_point_light_polygon_of[__jo_point_light_mesh_count] = (unsigned short *)jo_malloc((int)mesh->data.polygon_count * (int)sizeof(unsigned short));
    if (__jo_point_light_polygon_of[__jo_point_light_mesh_count] == JO_NULL)
        return (false);
    for (k = 0; k < (int)mesh->data.polygon_count; ++k)
        __jo_point_light_polygon_of[__jo_point_light_mesh_count][k] = 0xffff;
    // The block of its gouraud tables, copied in the work RAM
    first = 0xffff;
    last = -1;
    for (k = 0; k < (int)mesh->data.polygon_count; ++k)
    {
        if (!(mesh->data.attributes[k].draw_mode & JO_VDP1_COLOR_CALC_GOURAUD) || mesh->data.attributes[k].gouraud_table == 0)
            continue;
        first = JO_MIN(first, (int)mesh->data.attributes[k].gouraud_table);
        last = JO_MAX(last, (int)mesh->data.attributes[k].gouraud_table);
    }
    m = __jo_point_light_mesh_count;
    __jo_point_light_mesh_tables[m] = JO_NULL;
    if (last >= first)
    {
        __jo_point_light_mesh_tables[m] = (jo_color *)jo_malloc((last - first + 1) * 4 * (int)sizeof(jo_color));
        if (__jo_point_light_mesh_tables[m] == JO_NULL)
        {
            jo_free(__jo_point_light_polygon_of[m]);
            return (false);
        }
        jo_memcpy(__jo_point_light_mesh_tables[m], (const void *)(JO_VDP1_VRAM + JO_MULT_BY_8(first)), (unsigned int)((last - first + 1) * 4 * (int)sizeof(jo_color)));
    }
    __jo_point_light_mesh_table_first[m] = (unsigned short)(last >= first ? first : 0);
    __jo_point_light_mesh_table_count[m] = (unsigned short)(last >= first ? last - first + 1 : 0);
    __jo_point_light_mesh_dirty_first[m] = 0x7fffffff;
    __jo_point_light_mesh_dirty_last[m] = -1;
    __jo_point_light_mesh_last_first[m] = 0x7fffffff;
    __jo_point_light_mesh_last_last[m] = -1;
    __jo_point_light_mesh_table_second[m] = jo_point_light_second_tables(m);
    __jo_3d_gouraud_frame_offset = jo_point_light_frame_offset;
    __jo_point_light_mesh_seen[m] = true;
    __jo_point_light_mesh_radius[m] = jo_3d_mesh_get_bounding_sphere(mesh, &__jo_point_light_mesh_center[m]);
    if (!jo_point_light_make_shapes(m, mesh))
    {
        jo_free(__jo_point_light_polygon_of[m]);
        if (__jo_point_light_mesh_tables[m] != JO_NULL)
            jo_free(__jo_point_light_mesh_tables[m]);
        return (false);
    }
    __jo_point_light_meshes[__jo_point_light_mesh_count++] = mesh;
    jo_point_light_changed();
    for (k = 0; k < JO_MAX_POINT_LIGHTS; ++k)
    {
        __jo_point_lights[k].applied[m] = 0;
        __jo_point_lights[k].mesh_entries[m] = 0;
        __jo_point_lights[k].computed = false;
    }
    return (true);
}

void                                jo_3d_point_lights_set_mesh_seen(const jo_3d_mesh * const mesh, const bool seen)
{
    int                             m;
    int                             k;

    for (m = 0; m < __jo_point_light_mesh_count; ++m)
        if (__jo_point_light_meshes[m] == mesh)
        {
            // (seen again: the lights without shadows that skipped it are computed again (a lamp that doesn't move never
            // lit the rooms not seen at its first update))
            if (seen && !__jo_point_light_mesh_seen[m])
                for (k = 0; k < JO_MAX_POINT_LIGHTS; ++k)
                    if (__jo_point_lights[k].used && __jo_point_lights[k].partial)
                        __jo_point_lights[k].computed = false;
            __jo_point_light_mesh_seen[m] = seen;
            return;
        }
}

/** @brief Unit normal of the plane of 3 points (world, Q16.16): (b - a) x (c - a) */
static void                         jo_point_light_normal(const jo_pos3D_fixed * const a, const jo_pos3D_fixed * const b,
                                                          const jo_pos3D_fixed * const c, int * const n)
{
    // (x 2^(16 - shift): a shift right by a count in a variable (the SH-2 shifts by 1, 2, 8 or 16 bits) by a product)
    static const int                scales[17] =
    {
        65536, 32768, 16384, 8192, 4096, 2048, 1024, 512, 256, 128, 64, 32, 16, 8, 4, 2, 1
    };
    int                             u[3];
    int                             v[3];
    int                             w[3];
    int                             length;
    int                             high;
    int                             low;
    int                             shift;
    int                             k;

    // (the sides in fixed point, halved: the whole units only gave a normal 25 degrees off for a side of 1.9 units, the
    // floor normal for sides under 1 unit)
    u[0] = (b->x >> 1) - (a->x >> 1);
    u[1] = (b->y >> 1) - (a->y >> 1);
    u[2] = (b->z >> 1) - (a->z >> 1);
    v[0] = (c->x >> 1) - (a->x >> 1);
    v[1] = (c->y >> 1) - (a->y >> 1);
    v[2] = (c->z >> 1) - (a->z >> 1);
    // (the sides scaled down first, the squares stay in 32 bits: shifted right until they are in -128..128. The count from
    // the highest and the lowest of the 6 values (a shift keeps their order): the same count as the 6 values shifted by 1
    // bit until then, 1.6 % of the master CPU with a light that moves at each frame)
    high = JO_MAX(JO_MAX(JO_MAX(u[0], u[1]), JO_MAX(u[2], v[0])), JO_MAX(v[1], v[2]));
    low = JO_MIN(JO_MIN(JO_MIN(u[0], u[1]), JO_MIN(u[2], v[0])), JO_MIN(v[1], v[2]));
    for (shift = 0; high > 128 || low < -128; ++shift)
    {
        high >>= 1;
        low >>= 1;
    }
    if (shift > 16)
    {
        for (k = 0; k < 3; ++k)
        {
            // (an arithmetic shift by 16 bits: the high half, signed)
            u[k] = (short)((unsigned int)u[k] >> 16);
            v[k] = (short)((unsigned int)v[k] >> 16);
        }
        shift -= 16;
    }
    if (shift > 0)
        for (k = 0; k < 3; ++k)
        {
            u[k] = (int)(((long long)u[k] * scales[shift]) >> 16);
            v[k] = (int)(((long long)v[k] * scales[shift]) >> 16);
        }
    w[0] = u[1] * v[2] - u[2] * v[1];
    w[1] = u[2] * v[0] - u[0] * v[2];
    w[2] = u[0] * v[1] - u[1] * v[0];
    length = (int)jo_sqrt((unsigned int)(w[0] * w[0] + w[1] * w[1] + w[2] * w[2]));
    if (length == 0)
    {
        n[0] = 0;
        n[1] = -256;
        n[2] = 0;
        return;
    }
    // (x 256; by the division unit: the same quotient, without the routine of the library of the compiler)
    n[0] = jo_int_div(w[0] * 256, length);
    n[1] = jo_int_div(w[1] * 256, length);
    n[2] = jo_int_div(w[2] * 256, length);
}

/** @brief The light of a light at a point, its facing aside (gouraud units x 64 at the intensity 256, a face turned to the
 *  light), 0: not lit
 *  @param l Light
 *  @param p Point (world)
 *  @param seen_cache The rays of the shadows of the point already shot (see jo_point_light_compute()), JO_NULL: shot here
 *  @param d Output: the way from the light to the point (world units: x, y, z) and its length
 *  @param lamp Output: the point is in the lamp of the light (all its light, whatever the face)
 */
static int                          jo_point_light_reach(const jo_point_light * const l, const jo_pos3D_fixed * const p,
                                                         signed char * const seen_cache, int * const d, bool * const lamp)
{
    static const signed char        soft[JO_POINT_LIGHT_SOFT_RAYS][2] = {{0, 0}, {1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    jo_pos3D_fixed                  ray;
    jo_pos3D_fixed                  origin;
    int                             dx;
    int                             dy;
    int                             dz;
    int                             sx;
    int                             sz;
    int                             sd;
    int                             dist;
    int                             range;
    int                             cone;
    int                             seen;
    int                             k;
    int                             c;
    int                             q;
    unsigned int                    rr;
    unsigned int                    dd;
    unsigned int                    shift;

    *lamp = false;
    range = l->radius * JO_POINT_LIGHT_RANGE;
    dx = jo_fixed2int(p->x - l->position.x);
    dy = jo_fixed2int(p->y - l->position.y);
    dz = jo_fixed2int(p->z - l->position.z);
    if (JO_ABS(dx) > range || JO_ABS(dy) > range || JO_ABS(dz) > range)
        return (0);
    dist = (int)jo_sqrt((unsigned int)(dx * dx + dy * dy + dz * dz));
    if (dist > range)
        return (0);
    d[0] = dx;
    d[1] = dy;
    d[2] = dz;
    d[3] = dist;
    // The lamp (a bulb around the light): all its light, it shines
    if (dist <= JO_POINT_LIGHT_LAMP_SIZE)
    {
        *lamp = true;
        return ((int)((long long)l->strength * 256 / 64));
    }
    // A spot: in its cone (full light in the inner cone, less to its edge)
    cone = 256;
    if (l->spot && dist > 0)
    {
        c = jo_int_div(l->direction[0] * dx + l->direction[1] * dy + l->direction[2] * dz, dist);
        if (c <= l->cos_outer)
            return (0);
        if (c < l->cos_inner)
            cone = jo_int_div((c - l->cos_outer) * 256, l->cos_inner - l->cos_outer);
    }
    // A wall between the light and the point (a little before the point: its own polygon is not a wall), from the 5
    // points of the light (soft shadows). The points near the light (its lamp: a bulb around it) are always lit
    seen = JO_POINT_LIGHT_SOFT_RAYS;
    // (the rays of a point already shot for another polygon of the mesh: the same result, see jo_point_light_compute())
    if (seen_cache != JO_NULL && *seen_cache >= 0)
    {
        seen = *seen_cache;
        if (seen == 0)
            return (0);
    }
    else if (__jo_point_light_hit != JO_NULL && l->shadows)
    {
        seen = 0;
        for (k = 0; k < __jo_point_light_rays; ++k)
        {
            sx = dx - soft[k][0] * JO_POINT_LIGHT_SOFT_SIZE;
            sz = dz - soft[k][1] * JO_POINT_LIGHT_SOFT_SIZE;
            sd = (int)jo_sqrt((unsigned int)(sx * sx + dy * dy + sz * sz));
            if (sd <= 6)
                continue;
            origin.x = l->position.x + jo_int2fixed(soft[k][0] * JO_POINT_LIGHT_SOFT_SIZE);
            origin.y = l->position.y;
            origin.z = l->position.z + jo_int2fixed(soft[k][1] * JO_POINT_LIGHT_SOFT_SIZE);
            ray.x = jo_int_div(jo_int2fixed(sx), sd);
            ray.y = jo_int_div(jo_int2fixed(dy), sd);
            ray.z = jo_int_div(jo_int2fixed(sz), sd);
            if (!__jo_point_light_hit(&origin, &ray, jo_int2fixed(sd - 6)))
                ++seen;
        }
        seen = jo_int_div(seen * JO_POINT_LIGHT_SOFT_RAYS, __jo_point_light_rays);
        if (seen_cache != JO_NULL)
            *seen_cache = (signed char)seen;
        if (seen == 0)
            return (0);
    }
    // strength x radius^2 / (radius^2 + distance^2): 16 gouraud units (x 64) for JO_POINT_LIGHT_STRENGTH_DEFAULT in front of
    // the light. (32 bits: radius^2 / (radius^2 + distance^2) x 4096 first, a 64 bits division costs a lot: the flashes of
    // the shots are computed again at each shot)
    // (radius^2 x 4096 overflows from a radius of 1024: the 2 terms shifted together, the same ratio)
    rr = (unsigned int)(l->radius * l->radius);
    dd = (unsigned int)(dist * dist);
    // Keep the divisor in the positive range of the SH-2 division unit.
    shift = rr > 0xFFFFF || dd > 0x7FFFFFFF - rr ? 10 : 0;
    q = (int)jo_uint_div((rr >> shift) << 12, JO_MAX(1u, (rr >> shift) + (dd >> shift)));
    // (a positive strength: logical shifts, the same result; an arithmetic shift by more than 2 bits is a call of the library
    // of the compiler, 3 calls for each corner)
    if (l->strength >= 0)
        return ((int)(((((unsigned int)l->strength * (unsigned int)cone) >> 8) * (unsigned int)q) >> 10) * seen /
                JO_POINT_LIGHT_SOFT_RAYS);
    return ((((l->strength * cone) >> 8) * q >> 10) * seen / JO_POINT_LIGHT_SOFT_RAYS);
}

/** @brief How much a face takes of a light (x 256): turned toward it (both sides), at least its light at a grazing angle,
 *  none under its cut (see jo_3d_point_light_set_grazing())
 *  @param l Light
 *  @param n Normal of the face (unit vector x 256)
 *  @param d The way from the light (x, y, z, its length: see jo_point_light_reach())
 */
static  __jo_force_inline int       jo_point_light_facing(const jo_point_light * const l, const int * const n, const int * const d)
{
    int                             facing;

    if (d[3] <= 0)
        return (256);
    facing = jo_int_div(JO_ABS(n[0] * d[0] + n[1] * d[1] + n[2] * d[2]), d[3]);
    // (from the cut, the light rises from 0: a step there drew the edge of the light on a wall, from one corner to the
    // next)
    if (l->grazing_cut > 0)
        return (facing <= l->grazing_cut ? 0 : jo_int_div((facing - l->grazing_cut) * 256, 256 - l->grazing_cut));
    return (JO_MAX(facing, l->grazing));
}

/** @brief The light of a light on a corner (gouraud units x 64 at the intensity 256), 0: not lit */
static int                          jo_point_light_gain(const jo_point_light * const l, const jo_pos3D_fixed * const p, const int * const n,
                                                        signed char * const seen_cache)
{
    int                             d[4];
    int                             gain;
    bool                            lamp;

    gain = jo_point_light_reach(l, p, seen_cache, d, &lamp);
    if (gain == 0 || lamp)
        return (gain);
    return (gain >= 0 ? (int)(((unsigned int)gain * (unsigned int)jo_point_light_facing(l, n, d)) >> 8)
                      : (gain * jo_point_light_facing(l, n, d)) >> 8);
}

/** @brief Check if a light can light a polygon: false when jo_point_light_gain() is surely 0 on its 4 corners (its sphere
 *  out of reach of the light, behind a spot or out of its cone), without its corners
 *  @param l Light
 *  @param shape The sphere of the polygon
 *  @param range Reach of the light (world units)
 */
static  __jo_force_inline bool      jo_point_light_may_light_sphere(const jo_point_light * const l, const jo_point_light_shape * const shape,
                                                                    const int range)
{
    int                             dx;
    int                             dy;
    int                             dz;
    int                             reach;
    int                             along;
    int                             across;
    int                             lateral;

    dx = shape->center[0] - jo_fixed2int(l->position.x);
    dy = shape->center[1] - jo_fixed2int(l->position.y);
    dz = shape->center[2] - jo_fixed2int(l->position.z);
    reach = range + shape->radius;
    if (JO_ABS(dx) > reach || JO_ABS(dy) > reach || JO_ABS(dz) > reach || !l->spot)
        return (JO_ABS(dx) <= reach && JO_ABS(dy) <= reach && JO_ABS(dz) <= reach);
    // (a spot: the sphere out of the cone, out of the lamp (gain: the lamp is lit first). It touches the cone when its middle
    // is at most along x tan(cone) + radius / cos(cone) from the axis: compared squared, no square root)
    if (JO_MAX(JO_MAX(JO_ABS(dx), JO_ABS(dy)), JO_ABS(dz)) <= JO_POINT_LIGHT_LAMP_SIZE + shape->radius)
        return (true);
    along = jo_shift_right8(l->direction[0] * dx + l->direction[1] * dy + l->direction[2] * dz);
    across = jo_shift_right8(along * l->tan_outer + shape->radius * l->sec_outer);
    if (across < 0)
        return (false);
    // (a cone near 180 degrees: its tangent is huge, the square must stay in 32 bits; 46340^2 < 2^31)
    across = JO_MIN(across, 46340);
    lateral = dx * dx + dy * dy + dz * dz - along * along;
    return (lateral <= across * across);
}

/** @brief The polygon lit of a mesh (added to the list when it is lit for the first time), -1 if out of memory */
static int                          jo_point_light_polygon_index(const int mesh, const int k)
{
    jo_point_light_polygon          *p;
    const jo_color                  *table;
    int                             j;
    int                             capacity;

    if (__jo_point_light_polygon_of[mesh][k] != 0xffff)
        return (__jo_point_light_polygon_of[mesh][k]);
    if (__jo_point_light_polygon_count >= 0xffff)
        return (-1);
    if (__jo_point_light_polygon_count >= __jo_point_light_polygon_capacity)
    {
        capacity = __jo_point_light_polygon_capacity + 128;
        p = (jo_point_light_polygon *)jo_malloc(capacity * (int)sizeof(*p));
        if (p == JO_NULL)
            return (-1);
        if (__jo_point_light_polygons != JO_NULL)
        {
            jo_memcpy(p, __jo_point_light_polygons, (unsigned int)(__jo_point_light_polygon_count * (int)sizeof(*p)));
            jo_free(__jo_point_light_polygons);
        }
        __jo_point_light_polygons = p;
        __jo_point_light_polygon_capacity = capacity;
    }
    p = &__jo_point_light_polygons[__jo_point_light_polygon_count];
    p->table = __jo_point_light_meshes[mesh]->data.attributes[k].gouraud_table;
    p->mesh = (unsigned char)mesh;
    // (its colors as they are in the copy of the tables: no light on it yet)
    table = &__jo_point_light_mesh_tables[mesh][(p->table - __jo_point_light_mesh_table_first[mesh]) * 4];
    for (j = 0; j < 4; ++j)
        p->colors[j] = table[j];
    jo_point_light_brightest(&__jo_point_light_meshes[mesh]->data.attributes[k], p->top);
    for (j = 0; j < 3; ++j)
        p->top[j] = (unsigned char)JO_MIN(31, JO_POINT_LIGHT_GOURAUD_TOP - p->top[j]);
    jo_memset(p->sum, 0, sizeof(p->sum));
    __jo_point_light_polygon_of[mesh][k] = (unsigned short)__jo_point_light_polygon_count;
    return (__jo_point_light_polygon_count++);
}

/** @brief Compute the light of a light on the corners of the polygons of the meshes */
static void                         jo_point_light_compute(jo_point_light * const l)
{
    const jo_3d_mesh                *mesh;
    const jo_point_light_shape      *shape;
    const jo_point_light_grid       *grid;
    jo_point_light_entry            entry;
    jo_point_light_entry            *entries;
    int                             capacity;
    int                             m;
    int                             k;
    int                             j;
    int                             index;
    int                             lit;
    int                             gain;
    int                             reach;
    int                             range;
    int                             d[4];
    int                             normal[3];
    int                             facing;
    int                             point;
    short                           *way;
    int                             cx0;
    int                             cz0;
    int                             cx1;
    int                             cz1;
    int                             cx;
    int                             cz;
    int                             i;
    bool                            lamp;
    signed char                     *seen;

    // (the entries of the last compute: their memory used again. Freed and grown by 128 at each compute, a light that moves
    // at each frame copied its entries again and again)
    l->entry_count = 0;
    l->computed = true;

    l->partial = false;
    capacity = l->entry_capacity;
    range = l->radius * JO_POINT_LIGHT_RANGE;
    // (all the meshes first: out of memory, the loop stops, the next meshes have no entries)
    for (m = 0; m < __jo_point_light_mesh_count; ++m)
    {
        l->applied[m] = 0;
        l->mesh_first[m] = 0;
        l->mesh_entries[m] = 0;
    }
    for (m = 0; m < __jo_point_light_mesh_count; ++m)
    {
        l->applied[m] = 0;
        l->mesh_first[m] = (unsigned short)l->entry_count;
        l->mesh_entries[m] = 0;
        mesh = __jo_point_light_meshes[m];
        // (the meshes out of reach of the light)
        reach = __jo_point_light_mesh_radius[m] + l->radius * JO_POINT_LIGHT_RANGE;
        if (JO_ABS(jo_fixed2int(__jo_point_light_mesh_center[m].x - l->position.x)) > reach ||
            JO_ABS(jo_fixed2int(__jo_point_light_mesh_center[m].y - l->position.y)) > reach ||
            JO_ABS(jo_fixed2int(__jo_point_light_mesh_center[m].z - l->position.z)) > reach)
            continue;
        // (a light without shadows moves at each frame, a flash: only on the meshes seen. The others when they are seen, see
        // jo_3d_point_lights_set_mesh_seen())
        if (!l->shadows && !__jo_point_light_mesh_seen[m])
        {
            l->partial = true;
            continue;
        }
        // The rays of the shadows of each corner, shot once (a corner is shared by about 4 polygons): -1, not shot yet
        seen = l->shadows && __jo_point_light_hit != JO_NULL ? (signed char *)jo_malloc(mesh->data.point_count) : JO_NULL;
        if (seen != JO_NULL)
            jo_memset(seen, -1, mesh->data.point_count);
        // (a new stamp for the lights of the points of this mesh (the arrays are shared by the meshes); back to 1 after
        // 32767, the stamps cleared)
        if (++__jo_point_light_compute_stamp >= 0x7fff)
        {
            __jo_point_light_compute_stamp = 1;
            jo_memset(__jo_point_light_point_stamp, 0, __jo_point_light_point_capacity * (int)sizeof(unsigned short));
        }
        // (the cells of the grid in reach of the light (the middles of their polygons: the biggest sphere added), then a
        // polygon that the light can't reach, from its sphere: no corner read, no corner computed. A light that moves at
        // each frame (a torch, headlights) reaches a small part of a big mesh)
        grid = &__jo_point_light_grids[m];
        jo_point_light_cell_of(grid, jo_fixed2int(l->position.x) - range - grid->radius, jo_fixed2int(l->position.z) - range - grid->radius,
                               &cx0, &cz0);
        jo_point_light_cell_of(grid, jo_fixed2int(l->position.x) + range + grid->radius, jo_fixed2int(l->position.z) + range + grid->radius,
                               &cx1, &cz1);
        for (cz = cz0, cx = cx0, i = grid->start[cz * grid->nx + cx]; cz <= cz1; )
        {
            if (i >= grid->start[cz * grid->nx + cx + 1])
            {
                if (++cx > cx1)
                {
                    cx = cx0;
                    ++cz;
                }
                if (cz <= cz1)
                    i = grid->start[cz * grid->nx + cx];
                continue;
            }
            k = grid->polygons[i++];
            shape = &__jo_point_light_shapes[m][k];
            if (!jo_point_light_may_light_sphere(l, shape, range))
                continue;
            normal[0] = shape->normal[0];
            normal[1] = shape->normal[1];
            normal[2] = shape->normal[2];
            lit = 0;
            for (j = 0; j < 4; ++j)
            {
                // (the light at each point computed once for its polygons, with its way from the light: the face of each
                // polygon at each of its corners, the same light on both sides of an edge between 2 faces of one plane)
                point = mesh->data.polygons[k].vertices[j];
                way = __jo_point_light_point_way[point];
                if ((__jo_point_light_point_stamp[point] >> 1) != __jo_point_light_compute_stamp)
                {
                    __jo_point_light_point_reach[point] = jo_point_light_reach(l, &mesh->data.points[point],
                                                                                  seen != JO_NULL ? &seen[point] : JO_NULL, d, &lamp);
                    __jo_point_light_point_stamp[point] = (unsigned short)((__jo_point_light_compute_stamp << 1) | (lamp ? 1 : 0));
                    way[0] = (short)d[0];
                    way[1] = (short)d[1];
                    way[2] = (short)d[2];
                    way[3] = (short)d[3];
                }
                gain = __jo_point_light_point_reach[point];
                if (gain != 0 && !(__jo_point_light_point_stamp[point] & 1))
                {
                    d[0] = way[0];
                    d[1] = way[1];
                    d[2] = way[2];
                    d[3] = way[3];
                    facing = jo_point_light_facing(l, normal, d);
                    gain = gain >= 0 ? (int)(((unsigned int)gain * (unsigned int)facing) >> 8) : (gain * facing) >> 8;
                }
                entry.gain[j] = (unsigned short)JO_MIN(gain, 0xffff);
                lit |= gain;
            }
            if (!lit || (index = jo_point_light_polygon_index(m, k)) < 0)
                continue;
            entry.polygon = (unsigned short)index;
            if (l->entry_count >= capacity)
            {
                capacity = JO_MAX(128, capacity * 2);
                entries = (jo_point_light_entry *)jo_malloc(capacity * (int)sizeof(*entries));
                if (entries == JO_NULL)
                {
                    if (seen != JO_NULL)
                        jo_free(seen);
                    return;
                }
                if (l->entries != JO_NULL)
                {
                    jo_memcpy(entries, l->entries, (unsigned int)(l->entry_count * (int)sizeof(*entries)));
                    jo_free(l->entries);
                }
                l->entries = entries;
                l->entry_capacity = capacity;
            }
            l->entries[l->entry_count++] = entry;
            ++l->mesh_entries[m];
        }
        if (seen != JO_NULL)
            jo_free(seen);
    }
}

void                                jo_3d_point_lights_update(void)
{
    jo_point_light                  *l;
    int                             k;
    int                             m;
    int                             first;
    int                             last;
    unsigned short                  table;

    // (the copies of the last update are done: the tables in the work RAM can change)
    jo_dma_wait();
    // The lights added or moved: their old light removed, their light computed (on the meshes seen below)
    for (k = 0, l = __jo_point_lights; k < JO_MAX_POINT_LIGHTS; ++k, ++l)
        if (l->used && !l->computed)
        {
            jo_point_light_remove(l);
            jo_point_light_compute(l);
        }
    // The meshes seen: the lights at their intensity now (only the changes are computed)
    for (m = 0; m < __jo_point_light_mesh_count; ++m)
        if (__jo_point_light_mesh_seen[m])
            for (k = 0, l = __jo_point_lights; k < JO_MAX_POINT_LIGHTS; ++k, ++l)
                if (l->entries != JO_NULL)
                    jo_point_light_apply(l, m, jo_point_light_intensity(l));
    // The tables changed: copied into the VRAM by the DMA controller (the CPU goes on), into the copy that the frame drawn
    // by the VDP1 doesn't read (see __jo_point_light_mesh_table_second): with the changes of the last update too
    __jo_point_light_frame_copy ^= 1;
    for (m = 0; m < __jo_point_light_mesh_count; ++m)
    {
        first = __jo_point_light_mesh_dirty_first[m];
        last = __jo_point_light_mesh_dirty_last[m];
        table = __jo_point_light_mesh_table_first[m];
        if (__jo_point_light_mesh_table_second[m] != 0)
        {
            __jo_point_light_mesh_dirty_first[m] = JO_MIN(first, __jo_point_light_mesh_last_first[m]);
            __jo_point_light_mesh_dirty_last[m] = JO_MAX(last, __jo_point_light_mesh_last_last[m]);
            __jo_point_light_mesh_last_first[m] = first;
            __jo_point_light_mesh_last_last[m] = last;
            first = __jo_point_light_mesh_dirty_first[m];
            last = __jo_point_light_mesh_dirty_last[m];
            if (__jo_point_light_frame_copy)
                table = __jo_point_light_mesh_table_second[m];
        }
        __jo_point_light_mesh_dirty_first[m] = 0x7fffffff;
        __jo_point_light_mesh_dirty_last[m] = -1;
        if (last < first)
            continue;
        jo_dma_copy_async(&__jo_point_light_mesh_tables[m][first * 4], (void *)(JO_VDP1_VRAM + JO_MULT_BY_8(table + first)),
                          (unsigned int)((last - first + 1) * 4 * (int)sizeof(jo_color)));
    }
}

void                                jo_3d_point_lights_sample(const jo_pos3D_fixed * const position, int * const r, int * const g, int * const b)
{
    const jo_point_light            *l;
    jo_point_light_sample_entry     *e;
    int                             n[3];
    int                             dx;
    int                             dy;
    int                             dz;
    int                             length;
    int                             gain;
    int                             k;

    *r = 0;
    *g = 0;
    *b = 0;
    for (k = 0, l = __jo_point_lights; k < JO_MAX_POINT_LIGHTS; ++k, ++l)
    {
        if (jo_point_light_intensity(l) <= 0 || l->unsampled)
            continue;
        // (out of reach: before the square root and the ray of the light)
        dx = jo_fixed2int(position->x - l->position.x);
        dy = jo_fixed2int(position->y - l->position.y);
        dz = jo_fixed2int(position->z - l->position.z);
        length = l->radius * JO_POINT_LIGHT_RANGE;
        if (JO_ABS(dx) > length || JO_ABS(dy) > length || JO_ABS(dz) > length)
            continue;
        // (the same place as before: the cache, see jo_point_light_sample_entry. 2 entries per index: 2 objects whose places
        // have the same index don't compute their light again and again)
        e = &__jo_point_light_samples[(unsigned int)((position->x >> 16) * 7 + (position->y >> 16) * 13 + (position->z >> 16) * 31 + k * 17) &
                                      (JO_POINT_LIGHT_SAMPLE_CACHE - 2)];
        if (jo_point_light_sample_hit(&e[0], k, position))
        {
            gain = e[0].gain;
            e[0].recent = 0;
        }
        else if (jo_point_light_sample_hit(&e[1], k, position))
        {
            gain = e[1].gain;
            e[0].recent = 1;
        }
        else
        {
            // A face turned toward the light, then 0.7 of its light: an object has faces lit and faces in the dark
            length = (int)jo_sqrt((unsigned int)(dx * dx + dy * dy + dz * dz));
            if (length <= 0)
                length = 1;
            n[0] = jo_int_div(dx * 256, length);
            n[1] = jo_int_div(dy * 256, length);
            n[2] = jo_int_div(dz * 256, length);
            __jo_point_light_rays = 1;
            gain = jo_shift_right8(jo_point_light_gain(l, position, n, JO_NULL) * 180);
            __jo_point_light_rays = JO_POINT_LIGHT_SOFT_RAYS;
            // (in the entry not used last)
            e[0].recent = (unsigned char)(1 - e[0].recent);
            e += e[0].recent;
            e->generation = __jo_point_light_generation;
            e->light = k;
            e->position = *position;
            e->gain = gain;
        }
        if (gain <= 0)
            continue;
        // (gouraud units x 64 at the intensity 256, x the color / 64: gouraud units x 256)
        // (all positive: logical shifts, an arithmetic shift is a call of the library)
        gain = (int)((unsigned int)(gain * jo_point_light_intensity(l)) >> 8);
        *r += (int)((unsigned int)(gain * l->r) >> 6);
        *g += (int)((unsigned int)(gain * l->g) >> 6);
        *b += (int)((unsigned int)(gain * l->b) >> 6);
    }
    *r = (int)((unsigned int)*r >> 8);
    *g = (int)((unsigned int)*g >> 8);
    *b = (int)((unsigned int)*b >> 8);
}

void                                jo_3d_point_lights_clear(void)
{
    volatile jo_color               *table;
    jo_point_light_polygon          *p;
    int                             k;
    int                             j;

    // (the copy of jo_3d_point_lights_update() ended first: it would write the lit tables again after them)
    jo_dma_wait();
    // The colors of the gouraud tables as they were
    for (k = 0, p = __jo_point_light_polygons; k < __jo_point_light_polygon_count; ++k, ++p)
    {
        table = (volatile jo_color *)(JO_VDP1_VRAM + JO_MULT_BY_8(p->table));
        for (j = 0; j < 4; ++j)
            table[j] = p->colors[j];
    }
    for (k = 0; k < JO_MAX_POINT_LIGHTS; ++k)
    {
        if (__jo_point_lights[k].entries != JO_NULL)
            jo_free(__jo_point_lights[k].entries);
        __jo_point_lights[k].entries = JO_NULL;
        __jo_point_lights[k].entry_capacity = 0;
        __jo_point_lights[k].used = false;
    }
    jo_point_light_changed();
    // (the textures are freed with the meshes: others can come at the same addresses)
    jo_memset(__jo_point_light_texture_address, 0, sizeof(__jo_point_light_texture_address));
    jo_dma_wait();
    for (k = 0; k < __jo_point_light_mesh_count; ++k)
    {
        jo_free(__jo_point_light_polygon_of[k]);
        jo_point_light_free_shapes(k);
        if (__jo_point_light_mesh_tables[k] != JO_NULL)
            jo_free(__jo_point_light_mesh_tables[k]);
        __jo_point_light_mesh_tables[k] = JO_NULL;
    }
    jo_point_light_free_points();
    // (the second copies given back, the last ones first: see jo_3d_free_gouraud_tables())
    for (k = __jo_point_light_mesh_count - 1; k >= 0; --k)
        if (__jo_point_light_mesh_table_second[k] != 0)
            jo_3d_free_gouraud_tables(__jo_point_light_mesh_table_second[k], __jo_point_light_mesh_table_count[k]);
    __jo_point_light_frame_copy = 0;
    __jo_3d_gouraud_frame_offset = JO_NULL;
    __jo_point_light_mesh_count = 0;
    if (__jo_point_light_polygons != JO_NULL)
        jo_free(__jo_point_light_polygons);
    __jo_point_light_polygons = JO_NULL;
    __jo_point_light_polygon_count = 0;
    __jo_point_light_polygon_capacity = 0;
    __jo_point_light_hit = JO_NULL;
}

#endif /* !JO_COMPILE_WITH_3D_SUPPORT */

/*
** END OF FILE
*/
