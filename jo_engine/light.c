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
#include "jo/fs.h"
#include "jo/image.h"
#include "jo/palette.h"
#include "jo/vdp2_malloc.h"
#include "jo/3d.h"
#include "jo/model.h"
#include "jo/light.h"
#include "jo/glow.h"
#include "internal/3d.h"
#include "internal/core.h"
#include "internal/vdp1_command_pipeline.h"
#include "internal/vdp2_malloc.h"

#ifdef JO_COMPILE_WITH_3D_SUPPORT

/** @brief The gouraud of a corner that keeps the color of its polygon (16 on each channel) */
#define JO_POINT_LIGHT_NEUTRAL              (0x8000 | (16 << 10) | (16 << 5) | 16)
/** @brief The gouraud the VDP1 adds to a texel: texel + gouraud - 16, not saturated (over 31: it wraps, dark) */
#define JO_POINT_LIGHT_GOURAUD_TOP          (16 + 31)
/** @brief The cells of the grid of the polygons of a mesh (see jo_point_light_grid): at least this size (world units)... */
#define JO_POINT_LIGHT_CELL                 (64)
/** @brief ...and at most this many on a side (a bigger mesh: bigger cells) */
#define JO_POINT_LIGHT_GRID_SIDE            (32)
/** @brief The brightest texels of the textures read (an RGB texture is read once, see __jo_3d_brightest_texel()) */
#define JO_POINT_LIGHT_TEXTURE_CACHE        (16)
/** @brief The light of a face lit at a grazing angle (x 256: 0.15): a little light on the floor along a wall */
#define JO_POINT_LIGHT_GRAZING              (38)
/** @brief The part of the half angle of a spot where its light fades to its edge (x 256: its outer quarter, see
 *  jo_3d_point_light_set_spot_fade()) */
#define JO_POINT_LIGHT_SPOT_FADE            (64)
#define JO_POINT_LIGHT_SPOT_FADE_ALL        (256)
/** @brief The light in a polygon: at its corners, and in a grid of JO_POINT_LIGHT_DETAIL x JO_POINT_LIGHT_DETAIL parts where
 *  the light of a lamp changes too much to be drawn from the corners alone (a lamp near a big wall: its light in the
 *  middle of the wall, dark corners). The 3D draws such a polygon in parts, their corners at the points of the grid */
#define JO_POINT_LIGHT_DETAIL               (JO_3D_LIGHT_DETAIL)
#define JO_POINT_LIGHT_DETAIL_POINTS        (JO_3D_LIGHT_DETAIL_POINTS)
#define JO_POINT_LIGHT_DETAIL_WEIGHT        (JO_POINT_LIGHT_DETAIL * JO_POINT_LIGHT_DETAIL)
#define JO_POINT_LIGHT_DETAIL_LINE          (JO_POINT_LIGHT_DETAIL + 1)
/** @brief A polygon lit in detail: a point of its grid this far from the light of a lamp drawn from its corners (gouraud
 *  units x 64: 3/4 of a level)... */
#define JO_POINT_LIGHT_DETAIL_ERROR         (48)
/** @brief ...then the light of the other lamps in its grid too, when it is this far from their light drawn from the corners
 *  (1/4 of a level: their errors add up) */
#define JO_POINT_LIGHT_DETAIL_KEEP          (16)
/** @brief A grid drawn from fewer of its points when its light is no farther than this from the light drawn from them
 *  (JO_POINT_LIGHT_DETAIL_ERROR in gouraud units x 2^22, as the sums of the grids: x 65536) */
#define JO_POINT_LIGHT_DETAIL_FLAT          (JO_POINT_LIGHT_DETAIL_ERROR * 65536)
/** @brief The light in detail of a polygon no farther than this x its radius from the light (see jo_point_light_detail_near()) */
#define JO_POINT_LIGHT_DETAIL_NEAR          (3)
#define JO_POINT_LIGHT_NO_DETAIL            (JO_3D_LIGHT_NO_DETAIL)
/** @brief In the entries computed ahead (see jo_3d_point_lights_prepare()): the polygon needs its grid (a bit of the
 *  index of the light in detail of the entry, the grid is made when the light is put on the polygons) */
#define JO_POINT_LIGHT_DETAIL_NEEDED        (0x8000)
/** @brief The most light in detail at a point (gouraud units x 64: a short) */
#define JO_POINT_LIGHT_DETAIL_MAX           (32767)
/** @brief The grids allocated at once: of a light (its first ones), of the polygons */
#define JO_POINT_LIGHT_DETAIL_BLOCK         (16)
#define JO_POINT_LIGHT_DETAIL_GROWTH        (32)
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
/** @brief A light that flickers, pulses or changes color changes a little at each frame: on a polygon it lights weakly (under
 *  4 gouraud units at its full intensity: far from it, or turned away), a change under JO_POINT_LIGHT_FAR_STEP (of the
 *  intensity, or of a component of the color at the full intensity) moves the color by less than half a gouraud level. These
 *  polygons keep the light they have until it is that far from the one of the light (or the light is switched off): most of
 *  the polygons of a big light are not written again at each frame, only those near it. (gain: gouraud units x 64,
 *  intensity: 256 is full) */
#define JO_POINT_LIGHT_FAR_GAIN             (256)
#define JO_POINT_LIGHT_FAR_STEP             (32)
/** @brief The meshes don't write their weakly lit polygons in the same frame (a whole room written at once: a long frame):
 *  each mesh in its turn, one update out of JO_POINT_LIGHT_FAR_TURNS, unless the intensity is 2 steps away (less than a
 *  gouraud level) */
#define JO_POINT_LIGHT_FAR_TURNS            (4)
/** @brief JO_POINT_LIGHT_FAR_STEP in the unit of jo_point_light_far_change(): a component of the color x the intensity */
#define JO_POINT_LIGHT_FAR_CHANGE           (JO_POINT_LIGHT_FAR_STEP * 256)
static unsigned int                 __jo_point_light_update_count = 0;
_Static_assert(JO_POINT_LIGHT_FAR_GAIN * JO_POINT_LIGHT_FAR_STEP <= 64 * 256 / 2, "a far polygon is never half a gouraud level away");
/** @brief The work of the light of a polygon computed, in polygons whose light only changes its intensity */
#define JO_POINT_LIGHT_COMPUTE_WORK         (5)

/** @brief Half of a level of the sums of the light (gouraud units x 65536): the levels rounded to the nearest */
#define JO_POINT_LIGHT_HALF_LEVEL           (0x8000)

/** @brief A polygon lit by at least one light: its gouraud table, its mesh, its colors as read, the sum of its color, of
 *  half a level (the colors rounded to the nearest) and of the lights (gouraud units x 65536 for each component, the lights
 *  at the intensity applied to its mesh, see jo_point_light.applied: the light of a light is linear in its intensity, its
 *  change is added exactly) */
typedef struct
{
    unsigned short                  table;
    unsigned char                   mesh;
    jo_color                        colors[4];
    unsigned char                   top[3];         // The highest gouraud of each channel (red, green, blue): its brightest texel to 31
    unsigned short                  detail;         // Its grid (see JO_POINT_LIGHT_DETAIL), JO_POINT_LIGHT_NO_DETAIL: none
    bool                            dirty;          // Its colors to write (see jo_point_light_touch())
    bool                            dynamic_lit;    // In __jo_point_light_dynamic: its light of the dynamic lights is not 0
    int                             sum[4][3];
    unsigned int                    dynamic[4];     // The light of the dynamic lights on its corners (red, green and blue
                                                    // packed, see JO_POINT_LIGHT_DYNAMIC_BITS), computed again at each update
}                                   jo_point_light_polygon;

/** @brief A polygon of a mesh lit by the lights, computed once (the meshes don't move): its bounding sphere, its normal */
typedef struct
{
    short                           center[3];      // World units (the integer part of a jo_fixed: 16 bits)
    short                           radius;         // World units (0: a polygon the lights don't shade)
    short                           normal[3];      // Unit vector x 256
    unsigned short                  polygon;        // Its index in the mesh
}                                   jo_point_light_shape;

/** @brief The polygons of a mesh in a grid on the ground (x, z: their middle): a light reads only the cells in its reach */
typedef struct
{
    int                             x0;             // The corner of the grid (world units)
    int                             z0;
    int                             cell;           // The side of a cell (world units)
    unsigned int                    inverse;        // 2^32 / the side of a cell, rounded up (see jo_point_light_cell_of())
    int                             nx;             // Cells along x, along z
    int                             nz;
    int                             radius;         // The biggest sphere of a polygon (world units)
    unsigned short                  *start;         // The first polygon of each cell in the shapes of the mesh (nx x nz + 1)
}                                   jo_point_light_grid;

/** @brief The light of a light on a polygon (gouraud units x 64 at the intensity 256, color white) */
typedef struct
{
    unsigned short                  polygon;        // Index in __jo_point_light_polygons
    unsigned short                  gain[4];
    unsigned short                  detail;         // Its light in the grid of the polygon (in jo_point_light.details), the
                                                    // light drawn from the corners taken off, JO_POINT_LIGHT_NO_DETAIL: none
}                                   jo_point_light_entry;

/** @brief The light of a light computed ahead (see jo_3d_point_lights_prepare()): the same fields as in jo_point_light */
typedef struct
{
    jo_point_light_entry            *entries;       // (polygon: its index in its mesh, detail: with JO_POINT_LIGHT_DETAIL_NEEDED)
    int                             entry_count;
    int                             entry_capacity;
    short                           (*details)[JO_POINT_LIGHT_DETAIL_POINTS];
    int                             detail_count;
    int                             detail_capacity;
    unsigned short                  mesh_first[JO_MAX_POINT_LIGHT_MESHES];
    unsigned short                  mesh_entries[JO_MAX_POINT_LIGHT_MESHES];
    unsigned short                  mesh_near[JO_MAX_POINT_LIGHT_MESHES];
}                                   jo_point_light_ahead;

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
    bool                            moving;         // Computed at the last update too: it moves (a torch, headlights)
    bool                            coarse;         // Its light in detail computed at the middle and the middles of the
                                                    // edges of the grids only (it moves: see jo_point_light_entry_detail())
    bool                            prepared;       // Its light is computed in ahead: the next update puts it on the polygons
    bool                            urgent;         // Computed at the next update whatever its work (added, a mesh added or
                                                    // seen again: see jo_3d_point_lights_update())
    bool                            dynamic;        // Computed at each update on the corners in its reach, nothing kept (see
                                                    // jo_3d_point_light_set_dynamic())
    bool                            dynamic_shadows;    // See jo_3d_point_light_set_dynamic_shadows()
    unsigned short                  *dynamic_polygons;  // The polygons it lit when it was computed (a dynamic light)
    unsigned int                    (*dynamic_values)[4];   // Its light on their corners: taken off before it is computed again
    int                             dynamic_count;
    int                             dynamic_capacity;
    unsigned int                    dynamic_signature;  // Its place, color and intensity when it was computed
    int                             dynamic_wait;   // The updates since it changed without being computed (see
                                                    // jo_3d_point_lights_set_dynamic_turns())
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
    short                           (*details)[JO_POINT_LIGHT_DETAIL_POINTS];  // See jo_point_light_entry.detail
    int                             detail_count;
    int                             detail_capacity;
    unsigned short                  mesh_first[JO_MAX_POINT_LIGHT_MESHES];      // The entries of each mesh
    unsigned short                  mesh_entries[JO_MAX_POINT_LIGHT_MESHES];
    unsigned short                  mesh_near[JO_MAX_POINT_LIGHT_MESHES];       // The first ones of them: the polygons it doesn't
                                                                                // light weakly (see JO_POINT_LIGHT_FAR_GAIN)
    short                           applied[JO_MAX_POINT_LIGHT_MESHES];         // Intensity in the sums of the polygons of each mesh
    short                           applied_far[JO_MAX_POINT_LIGHT_MESHES];     // ...of its polygons it lights weakly (see
                                                                                // JO_POINT_LIGHT_FAR_GAIN)
    unsigned char                   applied_color[JO_MAX_POINT_LIGHT_MESHES][3];        // The same for its color
    unsigned char                   applied_far_color[JO_MAX_POINT_LIGHT_MESHES][3];
    jo_point_light_ahead            ahead;          // See jo_3d_point_lights_prepare()
    short                           glow;           // Id + 1 of its halo, 0: none (see jo_3d_point_light_set_glow())
    short                           glow_intensity; // Intensity of the halo when the light is at its full intensity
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
/** @brief jo_3d_point_lights_start_update() was called for the update of this frame: the copy of the frame is already chosen */
static bool                         __jo_point_light_update_started = false;
/** @brief The update runs while the CPUs draw (see jo_3d_point_lights_start_update()): the grids of the light in detail keep
 *  their colors of the last frame until it is done (a light is removed then added: a grid computed between the two would
 *  be drawn without this light) */
static unsigned char                __jo_point_light_updating = 0;
/** @brief The work of an update (polygons lit computed or changed, see jo_3d_point_lights_set_update_work()) */
static int                          __jo_point_light_update_work = JO_POINT_LIGHT_UPDATE_WORK;
/** @brief The first light of the next update (the lights left by the last one first) */
static int                          __jo_point_light_update_first = 0;
/** @brief The same for jo_3d_point_lights_prepare() */
static int                          __jo_point_light_prepare_first = 0;
/** @brief The game calls jo_3d_point_lights_prepare(): it computes the lights that moved, the update puts them */
static bool                         __jo_point_light_prepares = false;
static jo_point_light_polygon       *__jo_point_light_polygons = JO_NULL;
/** @brief The polygons whose lights changed (see jo_point_light_touch()): their colors written once in the update (a light
 *  that moves is removed then added at each frame) */
static unsigned short               *__jo_point_light_dirty = JO_NULL;
static int                          __jo_point_light_dirty_count = 0;
/** @brief The polygons whose colors are written by jo_point_light_write_job() (the list of the last update: the 2 lists
 *  are swapped at each update), the copy of the tables it writes, 1 while it runs (through the cache-through address) */
static unsigned short               *__jo_point_light_job_polygons = JO_NULL;
static int                          __jo_point_light_job_count = 0;
static int                          __jo_point_light_job_copy = 0;
static unsigned int                 __jo_point_light_job_frame;
static unsigned char                __jo_point_light_job_running = 0;

/** @brief Wait for the end of jo_point_light_write_job() (the slave CPU): before the polygons, their lists or the tables
 *  in the work RAM are moved, freed or read */
static void                         jo_point_light_wait_job(void)
{
    while (JO_SHARED(__jo_point_light_job_running))
        jo_cpu_pause();
}
/** @brief The light of the dynamic lights on a corner: red, green and blue in gouraud units x 4, 10 bits each in a word (a
 *  corner shared by the lights: one addition for each light). The light of a light on a corner is kept under 31 gouraud
 *  units: the lights together never go over 10 bits */
#define JO_POINT_LIGHT_DYNAMIC_BITS         (10)
#define JO_POINT_LIGHT_DYNAMIC_MASK         (0x3ff)
#define JO_POINT_LIGHT_DYNAMIC_MAX          (124)
_Static_assert(JO_MAX_POINT_LIGHTS * JO_POINT_LIGHT_DYNAMIC_MAX <= JO_POINT_LIGHT_DYNAMIC_MASK, "the dynamic lights of a corner in 10 bits");
/** @brief From gouraud units x 4 to the unit of the sums (gouraud units x 65536) */
#define JO_POINT_LIGHT_DYNAMIC_SHIFT        (14)
/** @brief A dynamic light reaches 2 x its radius (its light is 0 there: no edge), 4095 units at most (its distances
 *  squared x 256 in 32 bits) and 17 at least (the inverse of its reach squared x 256 in 32 bits) */
#define JO_POINT_LIGHT_DYNAMIC_RANGE        (2)
#define JO_POINT_LIGHT_DYNAMIC_REACH_MIN    (17)
#define JO_POINT_LIGHT_DYNAMIC_REACH_MAX    (4095)
/** @brief The polygons lit by the dynamic lights at the last update (indexes in __jo_point_light_polygons): their light
 *  is cleared at the next one */
static unsigned short               *__jo_point_light_dynamic = JO_NULL;
static int                          __jo_point_light_dynamic_count = 0;
/** @brief The meshes seen at the last update (see jo_point_light_dynamic_meshes_signature()), and the dynamic lights in one
 *  turn: when they change, all the dynamic lights are computed again */
static unsigned int                 __jo_point_light_dynamic_last = 0;
static bool                         __jo_point_light_dynamic_stale = true;
/** @brief See jo_3d_point_lights_set_dynamic_turns() */
static int                          __jo_point_light_dynamic_turns = 1;
/** @brief The meshes seen at the last update, in turns: a mesh seen again gets the light of the dynamic lights at once */
static bool                         __jo_point_light_dynamic_seen[JO_MAX_POINT_LIGHT_MESHES];
/** @brief The entries added to the record of a dynamic light when it is full */
#define JO_POINT_LIGHT_DYNAMIC_GROWTH       (128)
#define JO_POINT_LIGHT_SIGNATURE_STEP       (31)
/** @brief The grid of a polygon lit in detail (see JO_POINT_LIGHT_DETAIL) */
typedef struct
{
    int                             sums[JO_POINT_LIGHT_DETAIL_POINTS][3]; // The light of the lamps in detail at its points,
                                                    // the light drawn from the corners taken off (gouraud units x 2^22 for
                                                    // each component, see jo_point_light_apply())
    jo_color                        colors[JO_3D_LIGHT_DETAIL_GRID]; // Its colors, then the parts it needs (read by the 3D,
                                                    // see __jo_3d_light_detail_grid)
    unsigned short                  polygon;        // Its polygon (index in __jo_point_light_polygons)
    unsigned short                  mesh_polygon;   // Its polygon in its mesh (its attribute: JO_3D_LIGHT_IN_DETAIL, drawn
                                                    // with the grid)
    unsigned char                   dirty;          // Its colors to compute again (when a polygon is drawn with them, see
                                                    // jo_point_light_detail_grid())
    unsigned char                   kept_parts;     // The most parts it needed since it has a light in detail (see
                                                    // jo_point_light_detail_grid())
    unsigned short                  drawn;          // The update when a polygon was drawn with it for the last time (see
                                                    // jo_point_light_detail_drawn())
}                                   jo_point_light_shade_grid;
/** @brief A grid drawn within these updates is computed by the update (see jo_point_light_detail_drawn()) */
#define JO_POINT_LIGHT_DETAIL_DRAWN_UPDATES (2)
/** @brief A polygon was drawn with a grid whose colors could not be computed (during an update, see
 *  jo_point_light_detail_grid()): the next update looks for the grids left */
static unsigned char                __jo_point_light_detail_missed = 0;

/** @brief The grids of the polygons lit in detail, the grid of each polygon of each mesh (JO_POINT_LIGHT_NO_DETAIL: none) */
static jo_point_light_shade_grid    *__jo_point_light_shade_grids = JO_NULL;
static int                          __jo_point_light_shade_grid_count = 0;
static int                          __jo_point_light_shade_grid_capacity = 0;
static unsigned short               *__jo_point_light_detail_of[JO_MAX_POINT_LIGHT_MESHES];
/** @brief The meshes lit in detail (see jo_3d_point_lights_set_mesh_detail()) */
static bool                         __jo_point_light_mesh_detail_on[JO_MAX_POINT_LIGHT_MESHES];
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

/** @brief The light of a light computed again at the next update, whatever the work of this update (a light that would
 *  come late is seen: a room without its lamps)
 *  @param l Light
 */
static  __jo_force_inline void      jo_point_light_compute_now(jo_point_light * const l)
{
    l->computed = false;
    l->urgent = true;
}

/** @brief Intensity of a light now (0: off) */
static int                          jo_point_light_intensity(const jo_point_light * const l)
{
    return (__jo_point_lights_on && l->used && l->enabled ? l->intensity : 0);
}

/** @brief The light in detail of a point (gouraud units x 2^22, signed) in gouraud units x 65536 (a logical shift: an
 *  arithmetic shift is a call of the library) */
static  __jo_force_inline int       jo_point_light_detail_level(const int detail)
{
    return (detail >= 0 ? (int)((unsigned int)detail >> 6) : -(int)((unsigned int)-detail >> 6));
}

/** @brief A component of a color of the grid of a polygon (see jo_point_light_write_detail())
 *  @param value Gouraud units x 65536, the half level added
 *  @param detail The light in detail (see jo_point_light_detail_level())
 *  @param top The highest one
 */
static  __jo_force_inline unsigned int jo_point_light_detail_component(const int value, const int detail, const unsigned int top)
{
    int                             v;

    v = value + jo_point_light_detail_level(detail);
    if (v <= 0)
        return (0);
    return (JO_MIN((unsigned int)v >> 16, top));
}

/** @brief Write the colors of the grid of a polygon lit in detail (see JO_POINT_LIGHT_DETAIL): at each point, its colors and
 *  the light of its corners from its corners (bilinear, by steps along the edges A-D and B-C, then along each line), plus
 *  the light in detail of the lamps. (the components in registers: in arrays, each step wrote the stack in memory through
 *  the cache, 7000 cycles a polygon)
 */
/** @brief The parts per side the grid of a polygon needs (see JO_3D_LIGHT_DETAIL_PARTS): 2 x 2 when the light of its other
 *  points is the light drawn from its corners, the middles of its edges and its middle (no farther than
 *  JO_POINT_LIGHT_DETAIL_FLAT), JO_POINT_LIGHT_DETAIL x JO_POINT_LIGHT_DETAIL else
 *  @param sums Its light in detail (see jo_point_light_shade_grid)
 */
static int                          jo_point_light_detail_parts(const int (* const sums)[3])
{
    int                             d;
    int                             i;
    int                             j;
    int                             k;
    int                             c;

    for (j = 0; j <= JO_POINT_LIGHT_DETAIL; ++j)
        for (i = 0; i <= JO_POINT_LIGHT_DETAIL; ++i)
        {
            if (!(i & 1) && !(j & 1))
                continue;
            k = j * JO_POINT_LIGHT_DETAIL_LINE + i;
            for (c = 0; c < 3; ++c)
            {
                // (on a line of the 2 x 2 parts: from its 2 neighbours on it; the middle of a part: from its 4 corners)
                if (!(j & 1))
                    d = sums[k][c] - JO_DIV_BY_2(sums[k - 1][c]) - JO_DIV_BY_2(sums[k + 1][c]);
                else if (!(i & 1))
                    d = sums[k][c] - JO_DIV_BY_2(sums[k - JO_POINT_LIGHT_DETAIL_LINE][c]) - JO_DIV_BY_2(sums[k + JO_POINT_LIGHT_DETAIL_LINE][c]);
                else
                    d = sums[k][c] - JO_DIV_BY_4(sums[k - JO_POINT_LIGHT_DETAIL_LINE - 1][c]) - JO_DIV_BY_4(sums[k - JO_POINT_LIGHT_DETAIL_LINE + 1][c]) -
                        JO_DIV_BY_4(sums[k + JO_POINT_LIGHT_DETAIL_LINE - 1][c]) - JO_DIV_BY_4(sums[k + JO_POINT_LIGHT_DETAIL_LINE + 1][c]);
                if (JO_ABS(d) > JO_POINT_LIGHT_DETAIL_FLAT)
                    return (JO_POINT_LIGHT_DETAIL);
            }
        }
    return (JO_DIV_BY_2(JO_POINT_LIGHT_DETAIL));
}

/** @brief The light of a grid is the light drawn from the corners of its polygon (no farther than JO_POINT_LIGHT_DETAIL_FLAT):
 *  the lamps that lit it in detail moved away or went off
 *  @param sums Its light in detail (see jo_point_light_shade_grid)
 */
/** @brief No lamp lights the grid of a polygon in detail any more (its lamps went away or are switched off) */
static bool                         jo_point_light_detail_none(const int (* const sums)[3])
{
    int                             k;

    for (k = 0; k < JO_POINT_LIGHT_DETAIL_POINTS; ++k)
        if ((sums[k][0] | sums[k][1] | sums[k][2]) != 0)
            return (false);
    return (true);
}

static bool                         jo_point_light_detail_flat(const int (* const sums)[3])
{
    int                             k;

    for (k = 0; k < JO_POINT_LIGHT_DETAIL_POINTS; ++k)
        if (JO_ABS(sums[k][0]) > JO_POINT_LIGHT_DETAIL_FLAT || JO_ABS(sums[k][1]) > JO_POINT_LIGHT_DETAIL_FLAT ||
            JO_ABS(sums[k][2]) > JO_POINT_LIGHT_DETAIL_FLAT)
            return (false);
    return (true);
}

static void                         jo_point_light_write_detail(const jo_point_light_polygon * const p)
{
    const int                       *detail;
    jo_color                        *out;
    int                             corner[4][3];
    int                             red;
    int                             green;
    int                             blue;
    int                             red_step;
    int                             green_step;
    int                             blue_step;
    int                             c;
    int                             i;
    int                             j;

    // (the colors and the light of the corners: gouraud units x 4096; x 4 along an edge, x 4 along a line: x 65536)
    for (c = 0; c < 4; ++c)
    {
        corner[c][0] = (int)((unsigned int)(p->sum[c][0] - JO_POINT_LIGHT_HALF_LEVEL) >> 4);
        corner[c][1] = (int)((unsigned int)(p->sum[c][1] - JO_POINT_LIGHT_HALF_LEVEL) >> 4);
        corner[c][2] = (int)((unsigned int)(p->sum[c][2] - JO_POINT_LIGHT_HALF_LEVEL) >> 4);
    }
    detail = &__jo_point_light_shade_grids[p->detail].sums[0][0];
    out = __jo_point_light_shade_grids[p->detail].colors;
    for (j = 0; j <= JO_POINT_LIGHT_DETAIL; ++j)
    {
        red = corner[0][0] * (JO_POINT_LIGHT_DETAIL - j) + corner[3][0] * j;
        green = corner[0][1] * (JO_POINT_LIGHT_DETAIL - j) + corner[3][1] * j;
        blue = corner[0][2] * (JO_POINT_LIGHT_DETAIL - j) + corner[3][2] * j;
        red_step = corner[1][0] * (JO_POINT_LIGHT_DETAIL - j) + corner[2][0] * j - red;
        green_step = corner[1][1] * (JO_POINT_LIGHT_DETAIL - j) + corner[2][1] * j - green;
        blue_step = corner[1][2] * (JO_POINT_LIGHT_DETAIL - j) + corner[2][2] * j - blue;
        red = red * JO_POINT_LIGHT_DETAIL + JO_POINT_LIGHT_HALF_LEVEL;
        green = green * JO_POINT_LIGHT_DETAIL + JO_POINT_LIGHT_HALF_LEVEL;
        blue = blue * JO_POINT_LIGHT_DETAIL + JO_POINT_LIGHT_HALF_LEVEL;
        for (i = 0; i <= JO_POINT_LIGHT_DETAIL; ++i, detail += 3, ++out)
        {
            *out = (jo_color)(0x8000 | (jo_point_light_detail_component(blue, detail[2], p->top[2]) << 10) |
                              (jo_point_light_detail_component(green, detail[1], p->top[1]) << 5) |
                              jo_point_light_detail_component(red, detail[0], p->top[0]));
            red += red_step;
            green += green_step;
            blue += blue_step;
        }
    }
    // (the parts it needs: when the 3D asks for them, see jo_point_light_detail_grid())
    *out = 0;
}

/** @brief Write the colors of the corners of a polygon (its colors plus its lights) in the copy of the tables of its mesh
 *  @param p Polygon
 *  @param table Its table in the copy
 *  @remarks Not inlined: everything stays in registers
 */
static __attribute__((noinline)) void   jo_point_light_write_corners(const jo_point_light_polygon * const p, jo_color * const table)
{
    // (the highest sums: the sums are compared before they are shifted)
    const unsigned int              top_r = ((unsigned int)p->top[0] << 16) | 0xffff;
    const unsigned int              top_g = ((unsigned int)p->top[1] << 16) | 0xffff;
    const unsigned int              top_b = ((unsigned int)p->top[2] << 16) | 0xffff;
    unsigned int                    r;
    unsigned int                    g;
    unsigned int                    b;
    unsigned int                    d;
    int                             j;

    for (j = 0; j < 4; ++j)
    {
        r = (unsigned int)p->sum[j][0];
        g = (unsigned int)p->sum[j][1];
        b = (unsigned int)p->sum[j][2];
        d = p->dynamic[j];
        if (d != 0)
        {
            r += (d & JO_POINT_LIGHT_DYNAMIC_MASK) << JO_POINT_LIGHT_DYNAMIC_SHIFT;
            g += ((d >> JO_POINT_LIGHT_DYNAMIC_BITS) & JO_POINT_LIGHT_DYNAMIC_MASK) << JO_POINT_LIGHT_DYNAMIC_SHIFT;
            b += (d >> (2 * JO_POINT_LIGHT_DYNAMIC_BITS)) << JO_POINT_LIGHT_DYNAMIC_SHIFT;
        }
        if (r > top_r)
            r = top_r;
        if (g > top_g)
            g = top_g;
        if (b > top_b)
            b = top_b;
        // (the sums are positive: logical shifts)
        table[j] = (jo_color)(0x8000 | (((((b >> 16) << 5) | (g >> 16)) << 5) | (r >> 16)));
    }
}

/** @brief The tables of a mesh to copy into the VRAM (written by both CPUs, see jo_point_light_write_job(): not through the
 *  cache)
 *  @param mesh Mesh
 *  @param first First table written (from the first table of the mesh)
 *  @param last Last table written
 */
static void                         jo_point_light_mark_tables(const int mesh, const int first, const int last)
{
    if (first < JO_SHARED(__jo_point_light_mesh_dirty_first[mesh]))
        JO_SHARED(__jo_point_light_mesh_dirty_first[mesh]) = first;
    if (last > JO_SHARED(__jo_point_light_mesh_dirty_last[mesh]))
        JO_SHARED(__jo_point_light_mesh_dirty_last[mesh]) = last;
}

/** @brief Write the colors of a polygon in the copy of the tables of its mesh, its grid is computed again when it is drawn */
static void                         jo_point_light_write_polygon(const jo_point_light_polygon * const p)
{
    jo_3d_polygon_attribute         *attribute;
    jo_point_light_shade_grid       *grid;
    int                             index;

    index = p->table - __jo_point_light_mesh_table_first[p->mesh];
    jo_point_light_write_corners(p, &__jo_point_light_mesh_tables[p->mesh][index * 4]);
    if (p->detail != JO_POINT_LIGHT_NO_DETAIL)
    {
        grid = &__jo_point_light_shade_grids[p->detail];
        grid->dirty = 1;
        // (drawn from its corners when its lamps are gone: the slow path of the 3D no more, see jo_3d_light_detail_level().
        // Not when its light in detail is only weak for a while (a lamp that pulses or flickers): drawn as one then in parts
        // again, its texture moved each time by up to half a texel (the parts of a polygon don't show its texture exactly
        // where the polygon drawn as one does); it stays in parts while a lamp lights it in detail, with the most parts it
        // needed)
        attribute = &((jo_3d_mesh *)__jo_point_light_meshes[p->mesh])->data.attributes[grid->mesh_polygon];
        if (!jo_point_light_detail_flat(grid->sums))
            attribute->sort |= JO_3D_LIGHT_IN_DETAIL;
        else if (jo_point_light_detail_none(grid->sums))
        {
            attribute->sort &= (unsigned char)~JO_3D_LIGHT_IN_DETAIL;
            grid->kept_parts = 0;
        }
    }
    jo_point_light_mark_tables(p->mesh, index, index);
}

/** @brief A polygon whose lights changed: its colors written by the update (see jo_3d_point_lights_update())
 *  @param index Its index in __jo_point_light_polygons
 */
static  __jo_force_inline void      jo_point_light_touch(const int index)
{
    if (__jo_point_light_polygons[index].dirty)
        return;
    __jo_point_light_polygons[index].dirty = true;
    __jo_point_light_dirty[__jo_point_light_dirty_count++] = (unsigned short)index;
}

/** @brief The color of a light is not the one in the sums of the polygons of a mesh
 *  @param l Light
 *  @param color Color in the sums (see jo_point_light.applied_color)
 */
static  __jo_force_inline bool      jo_point_light_color_changed(const jo_point_light * const l, const unsigned char * const color)
{
    return (color[0] != l->r || color[1] != l->g || color[2] != l->b);
}

/** @brief How far the light in the sums of the polygons that a light lights weakly is from the light
 *  @param l Light
 *  @param m Mesh
 *  @param intensity Intensity of the light
 *  @return The biggest change of a component of the color x the intensity (see JO_POINT_LIGHT_FAR_CHANGE)
 */
static int                          jo_point_light_far_change(const jo_point_light * const l, const int m, const int intensity)
{
    const unsigned char * const     color = l->applied_far_color[m];
    const int                       before = l->applied_far[m];
    const int                       r = l->r * intensity - color[0] * before;
    const int                       g = l->g * intensity - color[1] * before;
    const int                       b = l->b * intensity - color[2] * before;
    int                             change;

    change = JO_ABS(r);
    if (JO_ABS(g) > change)
        change = JO_ABS(g);
    if (JO_ABS(b) > change)
        change = JO_ABS(b);
    return (change);
}

/** @brief The light in detail of a light on a polygon at another intensity or color: x the color, x the intensity, gouraud
 *  units x 2^22, signed: exact, no shift
 *  @param details Its light in the grid of the polygon
 *  @param sums Sums of the grid
 *  @param change Change of each component of the color x the intensity
 */
static void                         jo_point_light_apply_detail(const short * const details, int (* const sums)[3], const int * const change)
{
    int                             j;

    for (j = 0; j < JO_POINT_LIGHT_DETAIL_POINTS; ++j)
    {
        sums[j][0] += details[j] * change[0];
        sums[j][1] += details[j] * change[1];
        sums[j][2] += details[j] * change[2];
    }
}

static  __jo_force_inline void      jo_point_light_add_corner(int * const sum, const int gain, const int r, const int g, const int b)
{
    sum[0] += gain * r;
    sum[1] += gain * g;
    sum[2] += gain * b;
}

/** @brief The change of the light of a light on some polygons added to their sums: their gains x the change
 *  @param e First entry
 *  @param count Entry count
 *  @param change Change of each component (see jo_point_light_component())
 *  @remarks Not inlined: the 3 changes and the pointers in registers
 */
static __attribute__((noinline)) void   jo_point_light_add_change(const jo_point_light_entry *e, int count, const int * const change)
{
    const int                       r = change[0];
    const int                       g = change[1];
    const int                       b = change[2];
    jo_point_light_polygon          *p;

    for (; count > 0; --count, ++e)
    {
        p = &__jo_point_light_polygons[e->polygon];
        jo_point_light_add_corner(p->sum[0], e->gain[0], r, g, b);
        jo_point_light_add_corner(p->sum[1], e->gain[1], r, g, b);
        jo_point_light_add_corner(p->sum[2], e->gain[2], r, g, b);
        jo_point_light_add_corner(p->sum[3], e->gain[3], r, g, b);
        if (!p->dirty)
            jo_point_light_touch(e->polygon);
    }
}

/** @brief A component of the color of a light at an intensity: x a gain, gouraud units x 65536 (a gain: gouraud units x 64 at
 *  the intensity 256, a component: 0 to 255). A whole number for each color and intensity: what was added to the sums is
 *  taken off exactly
 *  @param component Component of the color (0 to 255)
 *  @param intensity Intensity
 */
static  __jo_force_inline int       jo_point_light_component(const int component, const int intensity)
{
    return ((int)((unsigned int)(component * intensity) >> 6));
}

/** @brief The light of a light on the polygons of a mesh at another intensity or color: the difference is added to their
 *  sums (the light of a corner is its gain x each component of the color at the intensity, see jo_point_light_component())
 *  @param l Light
 *  @param m Mesh
 *  @param intensity Intensity (0: its light is removed)
 */
static void                         jo_point_light_apply(jo_point_light * const l, const int m, const int intensity)
{
    const int                       color[3] = {l->r, l->g, l->b};
    const jo_point_light_entry      *entries;
    const jo_point_light_entry      *e;
    const jo_point_light_polygon    *p;
    unsigned char                   *applied;
    const int                       near_before = l->applied[m];
    const int                       far_before = l->applied_far[m];
    int                             change[3];
    int                             detail_change[3];
    int                             difference;
    int                             i;
    int                             j;
    bool                            near_changed;
    bool                            far_changed;

    near_changed = near_before != intensity || (intensity != 0 && jo_point_light_color_changed(l, l->applied_color[m]));
    far_changed = far_before != intensity || (intensity != 0 && jo_point_light_color_changed(l, l->applied_far_color[m]));
    // (the polygons it lights weakly: when its light moved enough, when it is switched off or on)
    if (far_changed && intensity != 0 && far_before != 0)
    {
        difference = jo_point_light_far_change(l, m, intensity);
        if (difference < JO_POINT_LIGHT_FAR_CHANGE ||
            (difference < 2 * JO_POINT_LIGHT_FAR_CHANGE && (__jo_point_light_update_count + (unsigned int)m) % JO_POINT_LIGHT_FAR_TURNS != 0))
            far_changed = false;
    }
    entries = &l->entries[l->mesh_first[m]];
    if (near_changed)
    {
        applied = l->applied_color[m];
        for (j = 0; j < 3; ++j)
        {
            change[j] = jo_point_light_component(color[j], intensity) - jo_point_light_component(applied[j], near_before);
            detail_change[j] = color[j] * intensity - applied[j] * near_before;
            applied[j] = (unsigned char)color[j];
        }
        l->applied[m] = (short)intensity;
        jo_point_light_add_change(entries, l->mesh_near[m], change);
        if (l->detail_count != 0)
            for (i = 0, e = entries; i < l->mesh_near[m]; ++i, ++e)
            {
                p = &__jo_point_light_polygons[e->polygon];
                // (in a register: in a game whose lights never change, GCC 16 reads its field through macl, mov.w @(16,macl), refused by the assembler)
                __asm__("" : "+r" (p));
                if (e->detail != JO_POINT_LIGHT_NO_DETAIL && p->detail != JO_POINT_LIGHT_NO_DETAIL)
                    jo_point_light_apply_detail(l->details[e->detail], __jo_point_light_shade_grids[p->detail].sums, detail_change);
            }
    }
    if (far_changed)
    {
        applied = l->applied_far_color[m];
        for (j = 0; j < 3; ++j)
        {
            change[j] = jo_point_light_component(color[j], intensity) - jo_point_light_component(applied[j], far_before);
            applied[j] = (unsigned char)color[j];
        }
        l->applied_far[m] = (short)intensity;
        jo_point_light_add_change(&entries[l->mesh_near[m]], l->mesh_entries[m] - l->mesh_near[m], change);
    }
}

/** @brief Remove the light of a light from all the meshes (before its light on the polygons changes) */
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
            l->dynamic = false;
            l->grazing = JO_POINT_LIGHT_GRAZING;
            l->spot_fade = JO_POINT_LIGHT_SPOT_FADE;
            l->urgent = true;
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

/** @brief The 2 waves of jo_3d_light_flicker(): their speeds for each unit of time, the phases given by the seed, their
 *  weights (out of 1 << JO_LIGHT_FLICKER_WEIGHT_SHIFT); the noise: this share of the depth */
#define JO_LIGHT_FLICKER_SLOW_SPEED         JO_DEG_TO_ANGLE(7)
#define JO_LIGHT_FLICKER_FAST_SPEED         JO_DEG_TO_ANGLE(23)
#define JO_LIGHT_FLICKER_SLOW_PHASE         JO_DEG_TO_ANGLE(97)
#define JO_LIGHT_FLICKER_FAST_PHASE         JO_DEG_TO_ANGLE(211)
#define JO_LIGHT_FLICKER_SLOW_WEIGHT        (5)
#define JO_LIGHT_FLICKER_FAST_WEIGHT        (3)
#define JO_LIGHT_FLICKER_WEIGHT_SHIFT       (3)
#define JO_LIGHT_FLICKER_NOISE_SHIFT        (3)

int                                 jo_3d_light_flicker(const int time, const int seed, const int intensity, const int depth)
{
    jo_fixed                        wave;
    int                             noise;
    int                             fall;

    wave = JO_LIGHT_FLICKER_SLOW_WEIGHT * jo_sin_angle((jo_angle)(time * JO_LIGHT_FLICKER_SLOW_SPEED + seed * JO_LIGHT_FLICKER_SLOW_PHASE)) +
        JO_LIGHT_FLICKER_FAST_WEIGHT * jo_sin_angle((jo_angle)(time * JO_LIGHT_FLICKER_FAST_SPEED + seed * JO_LIGHT_FLICKER_FAST_PHASE));
    wave = JO_DIV_BY_2(JO_FIXED_1 - (wave >> JO_LIGHT_FLICKER_WEIGHT_SHIFT));
    noise = depth >> JO_LIGHT_FLICKER_NOISE_SHIFT;
    fall = jo_fixed2int(wave * (depth - noise));
    if (noise > 0)
        fall += jo_random(noise);
    return (intensity - JO_MIN(fall, depth));
}

void                                jo_3d_point_light_set_intensity(const int id, const int intensity)
{
    jo_point_light                  *l;

    if ((l = jo_point_light_get(id)) == JO_NULL || l->intensity == intensity)
        return;
    l->intensity = JO_MAX(0, JO_MIN(intensity, 256));
    if (l->glow != 0)
        jo_3d_glow_set_intensity(l->glow - 1, l->glow_intensity * l->intensity / 256);
}

void                                jo_3d_point_light_set_color(const int id, const unsigned char r, const unsigned char g, const unsigned char b)
{
    jo_point_light                  *l;

    if ((l = jo_point_light_get(id)) == JO_NULL)
        return;
    // (the update adds the difference to the polygons: the color in their sums is kept, see jo_point_light.applied_color)
    l->r = r;
    l->g = g;
    l->b = b;
    if (l->glow != 0)
        jo_3d_glow_set_color(l->glow - 1, r, g, b);
}

void                                jo_3d_point_light_set_position(const int id, const jo_pos3D_fixed * const position)
{
    jo_point_light                  *l;

    if ((l = jo_point_light_get(id)) == JO_NULL)
        return;
    l->position = *position;
    l->computed = false;
    jo_point_light_changed();
    if (l->glow != 0)
        jo_3d_glow_set_position(l->glow - 1, position);
}

void                                jo_3d_point_light_set_glow(const int id, const int glow_id, const int intensity)
{
    jo_point_light                  *l;

    if ((l = jo_point_light_get(id)) == JO_NULL)
        return;
    l->glow = (short)(glow_id + 1);
    l->glow_intensity = (short)intensity;
    if (glow_id < 0)
        return;
    jo_3d_glow_set_position(glow_id, &l->position);
    jo_3d_glow_set_intensity(glow_id, intensity * l->intensity / 256);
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
        jo_point_light_compute_now(&__jo_point_lights[k]);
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
void                                __jo_3d_brightest_texel(const jo_3d_polygon_attribute * const a, unsigned char * const brightest)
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
    __jo_point_light_shapes[m] = JO_NULL;
    __jo_point_light_grids[m].start = JO_NULL;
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
    // (the high word of a 64 bits product by the inverse of the side: one instruction, exact for the distances of a grid)
    *cx = x <= grid->x0 ? 0 : JO_MIN(grid->nx - 1, (int)(((unsigned long long)(unsigned int)(x - grid->x0) * grid->inverse) >> 32));
    *cz = z <= grid->z0 ? 0 : JO_MIN(grid->nz - 1, (int)(((unsigned long long)(unsigned int)(z - grid->z0) * grid->inverse) >> 32));
}

/** @brief The grid of the polygons of a mesh (see jo_point_light_grid), from their spheres: they are sorted cell by cell (a
 *  light reads them in the order of the memory), without the polygons that the lights don't shade
 *  @return false if out of memory
 */
static bool                         jo_point_light_make_grid(const int m, const int count)
{
    jo_point_light_grid             *grid;
    const jo_point_light_shape      *shape;
    jo_point_light_shape            *sorted;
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
    grid->inverse = 0xffffffffu / (unsigned int)grid->cell + 1;
    grid->nx = (x1 - grid->x0) / grid->cell + 1;
    grid->nz = (z1 - grid->z0) / grid->cell + 1;
    cells = grid->nx * grid->nz;
    grid->start = (unsigned short *)jo_malloc((cells + 1) * (int)sizeof(unsigned short));
    if (grid->start == JO_NULL)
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
    sorted = (jo_point_light_shape *)jo_malloc(JO_MAX(grid->start[cells], 1) * (int)sizeof(*sorted));
    if (sorted == JO_NULL)
        return (false);
    for (k = 0, shape = __jo_point_light_shapes[m]; k < count; ++k, ++shape)
        if (shape->radius != 0)
        {
            jo_point_light_cell_of(grid, shape->center[0], shape->center[2], &cx, &cz);
            sorted[grid->start[cz * grid->nx + cx]++] = *shape;
        }
    jo_free(__jo_point_light_shapes[m]);
    __jo_point_light_shapes[m] = sorted;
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
        shape->polygon = (unsigned short)k;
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

/** @brief The grids of the polygons of a lit mesh (see __jo_3d_light_details) */
static const unsigned short         *jo_point_light_details(const jo_3d_polygon * const polygons)
{
    int                             m;

    for (m = 0; m < __jo_point_light_mesh_count; ++m)
        if (__jo_point_light_meshes[m]->data.polygons == polygons)
            return (__jo_point_light_detail_of[m]);
    return (JO_NULL);
}

/** @brief The colors of a grid, computed again when its lights changed, and the parts it needs when the polygon would be drawn
 *  in more than 2 x 2 parts (see __jo_3d_light_detail_grid). (both CPUs draw: one of them computes a grid, the other one may
 *  compute it again in the same frame, the same colors; read without the cache, the other CPU may have computed them; done
 *  when they are written) */
static const jo_color               *jo_point_light_detail_grid(const unsigned int detail, const int parts)
{
    jo_point_light_shade_grid       *grid;
    jo_color                        *colors;
    int                             needed;

    grid = &__jo_point_light_shade_grids[detail];
    needed = (int)(unsigned short)JO_SHARED(__jo_point_light_update_count);
    if (JO_SHARED(grid->drawn) != (unsigned short)needed)
        JO_SHARED(grid->drawn) = (unsigned short)needed;
    if (JO_SHARED(grid->dirty))
    {
        // (during an update its lights change: its colors of the last update, the next update computes them (a polygon
        // drawn by the slave CPU at the start of each frame was never computed again: its light of long ago))
        if (JO_SHARED(__jo_point_light_updating))
            JO_SHARED(__jo_point_light_detail_missed) = 1;
        else
        {
            jo_point_light_write_detail(&__jo_point_light_polygons[grid->polygon]);
            JO_SHARED(grid->dirty) = 0;
        }
    }
    colors = (jo_color *)JO_CACHE_THROUGH(grid->colors);
    if (parts > JO_DIV_BY_2(JO_POINT_LIGHT_DETAIL) && colors[JO_3D_LIGHT_DETAIL_PARTS] == 0 && !JO_SHARED(__jo_point_light_updating))
    {
        // (never fewer parts than before while its lamps light it: see jo_point_light_write_polygon())
        needed = jo_point_light_detail_parts(grid->sums);
        if (needed < JO_SHARED(grid->kept_parts))
            needed = JO_SHARED(grid->kept_parts);
        else
            JO_SHARED(grid->kept_parts) = (unsigned char)needed;
        colors[JO_3D_LIGHT_DETAIL_PARTS] = (jo_color)needed;
    }
    return (colors);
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
    // (the tables in the work RAM are written by the slave CPU: read without the cache of this one)
    jo_point_light_wait_job();
    jo_memcpy(colors, (const void *)JO_CACHE_THROUGH(__jo_point_light_mesh_tables[m]), (unsigned int)(count * 4 * (int)sizeof(jo_color)));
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
    __jo_point_light_detail_of[__jo_point_light_mesh_count] = (unsigned short *)jo_malloc((int)mesh->data.polygon_count * (int)sizeof(unsigned short));
    if (__jo_point_light_detail_of[__jo_point_light_mesh_count] == JO_NULL)
    {
        jo_free(__jo_point_light_polygon_of[__jo_point_light_mesh_count]);
        return (false);
    }
    __jo_point_light_mesh_detail_on[__jo_point_light_mesh_count] = true;
    for (k = 0; k < (int)mesh->data.polygon_count; ++k)
    {
        __jo_point_light_polygon_of[__jo_point_light_mesh_count][k] = 0xffff;
        __jo_point_light_detail_of[__jo_point_light_mesh_count][k] = JO_POINT_LIGHT_NO_DETAIL;
    }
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
            jo_free(__jo_point_light_detail_of[m]);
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
    __jo_3d_light_details = jo_point_light_details;
    __jo_3d_light_detail_grid = jo_point_light_detail_grid;
    __jo_point_light_mesh_seen[m] = true;
    __jo_point_light_mesh_radius[m] = jo_3d_mesh_get_bounding_sphere(mesh, &__jo_point_light_mesh_center[m]);
    if (!jo_point_light_make_shapes(m, mesh))
    {
        jo_free(__jo_point_light_polygon_of[m]);
        jo_free(__jo_point_light_detail_of[m]);
        if (__jo_point_light_mesh_tables[m] != JO_NULL)
            jo_free(__jo_point_light_mesh_tables[m]);
        return (false);
    }
    __jo_point_light_meshes[__jo_point_light_mesh_count++] = mesh;
    ++__jo_3d_light_detail_generation;
    jo_point_light_changed();
    for (k = 0; k < JO_MAX_POINT_LIGHTS; ++k)
    {
        __jo_point_lights[k].applied[m] = 0;
        __jo_point_lights[k].applied_far[m] = 0;
        __jo_point_lights[k].mesh_entries[m] = 0;
        __jo_point_lights[k].mesh_near[m] = 0;
        jo_point_light_compute_now(&__jo_point_lights[k]);
    }
    return (true);
}

void                                jo_3d_point_lights_set_mesh_detail(const jo_3d_mesh * const mesh, const bool detail)
{
    int                             m;
    int                             k;

    for (m = 0; m < __jo_point_light_mesh_count; ++m)
        if (__jo_point_light_meshes[m] == mesh && __jo_point_light_mesh_detail_on[m] != detail)
        {
            __jo_point_light_mesh_detail_on[m] = detail;
            // (the lights computed again: their grids on its polygons, or none)
            for (k = 0; k < JO_MAX_POINT_LIGHTS; ++k)
                jo_point_light_compute_now(&__jo_point_lights[k]);
            return;
        }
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
                        jo_point_light_compute_now(&__jo_point_lights[k]);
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
    // (constant shifts: a shift by a variable is a call of the library)
    if (rr > 0xFFFFF || dd > 0x7FFFFFFF - rr)
        q = (int)jo_uint_div((rr >> 10) << 12, JO_MAX(1u, (rr >> 10) + (dd >> 10)));
    else
        q = (int)jo_uint_div(rr << 12, JO_MAX(1u, rr + dd));
    // (a positive strength: logical shifts, the same result; an arithmetic shift by more than 2 bits is a call of the library
    // of the compiler, 3 calls for each corner)
    // (all the rays of the shadows: no multiplication and no division)
    if (l->strength >= 0 && seen == JO_POINT_LIGHT_SOFT_RAYS)
        return ((int)(((((unsigned int)l->strength * (unsigned int)cone) >> 8) * (unsigned int)q) >> 10));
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

    // (a light at a grazing angle taken in full: the face doesn't matter, no division)
    if (d[3] <= 0 || (l->grazing >= 256 && l->grazing_cut <= 0))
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

/** @brief The next polygon that a light can light (see jo_point_light_may_light_sphere())
 *  @param l Light
 *  @param shape The first polygon to check
 *  @param end The end of the polygons
 *  @param range Reach of the light (world units)
 *  @return end if none
 *  @remarks Not inlined: most polygons are only checked, in registers
 */
static __attribute__((noinline)) const jo_point_light_shape     *jo_point_light_next_lit(const jo_point_light * const l, const jo_point_light_shape *shape,
                                                                                        const jo_point_light_shape * const end, const int range)
{
    while (shape != end && !jo_point_light_may_light_sphere(l, shape, range))
        ++shape;
    return (shape);
}

/** @brief The sine of an angle from its cosine (x 256) */
static unsigned int                 jo_point_light_sine(const int cosine)
{
    return (jo_sqrt((unsigned int)JO_MAX(65536 - cosine * cosine, 0)));
}

/** @brief How far a light goes along an axis: its reach, less for a spot turned away from it (the cells of the grid beside
 *  the cone are not read)
 *  @param l Light
 *  @param range Reach of the light (world units)
 *  @param along The direction of the spot along this axis (x 256)
 *  @param sines The sine from the axis to the middle of the cone x the one of its half angle: the same for the 2 ways of the axis (a spot only)
 *  @return World units
 */
static int                          jo_point_light_axis_reach(const jo_point_light * const l, const int range, const int along, const int sines)
{
    int                             cosine;

    // (the angle between the axis and the nearest direction of the cone: a - b, a: from the axis to its middle, b: its half
    // angle. cos(a - b) = cos a cos b + sin a sin b, x 65536)
    if (!l->spot || along >= l->cos_outer)
        return (range);
    cosine = along * l->cos_outer + sines;
    // (rounded up: 2 / 256 for the sines. The lamp itself lights all around)
    return (JO_MIN(range, JO_MAX(((JO_MAX(cosine, 0) >> 8) + 2) * range / 256, 0) + JO_POINT_LIGHT_LAMP_SIZE + 1));
}

/** @brief A polygon near the light for its size: no farther than JO_POINT_LIGHT_DETAIL_NEAR x its radius (farther, the light
 *  changes little over it: the light of its corners is near enough, its light in detail not computed)
 *  @param l Light
 *  @param shape The sphere of the polygon
 */
static  __jo_force_inline bool      jo_point_light_detail_near(const jo_point_light * const l, const jo_point_light_shape * const shape)
{
    int                             dx;
    int                             dy;
    int                             dz;
    int                             near;

    dx = shape->center[0] - jo_fixed2int(l->position.x);
    dy = shape->center[1] - jo_fixed2int(l->position.y);
    dz = shape->center[2] - jo_fixed2int(l->position.z);
    near = shape->radius * JO_POINT_LIGHT_DETAIL_NEAR;
    if (JO_ABS(dx) > near || JO_ABS(dy) > near || JO_ABS(dz) > near)
        return (false);
    return (dx * dx + dy * dy + dz * dz <= near * near);
}

/** @brief The polygon lit of a mesh (added to the list when it is lit for the first time), -1 if out of memory */
static int                          jo_point_light_polygon_index(const int mesh, const int k)
{
    jo_point_light_polygon          *p;
    unsigned short                  *dirty;
    unsigned short                  *dynamic;
    unsigned short                  *job;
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
        dirty = (unsigned short *)jo_malloc(capacity * (int)sizeof(*dirty));
        dynamic = (unsigned short *)jo_malloc(capacity * (int)sizeof(*dynamic));
        job = (unsigned short *)jo_malloc(capacity * (int)sizeof(*job));
        if (p == JO_NULL || dirty == JO_NULL || dynamic == JO_NULL || job == JO_NULL)
        {
            if (p != JO_NULL)
                jo_free(p);
            if (dirty != JO_NULL)
                jo_free(dirty);
            if (dynamic != JO_NULL)
                jo_free(dynamic);
            if (job != JO_NULL)
                jo_free(job);
            return (-1);
        }
        // (the slave CPU may still write the colors of the last update from the arrays freed here)
        jo_point_light_wait_job();
        if (__jo_point_light_polygons != JO_NULL)
        {
            jo_memcpy(p, __jo_point_light_polygons, (unsigned int)(__jo_point_light_polygon_count * (int)sizeof(*p)));
            jo_memcpy(dirty, __jo_point_light_dirty, (unsigned int)(__jo_point_light_dirty_count * (int)sizeof(*dirty)));
            jo_memcpy(dynamic, __jo_point_light_dynamic, (unsigned int)(__jo_point_light_dynamic_count * (int)sizeof(*dynamic)));
            jo_free(__jo_point_light_polygons);
            jo_free(__jo_point_light_dirty);
            jo_free(__jo_point_light_dynamic);
            jo_free(__jo_point_light_job_polygons);
        }
        __jo_point_light_dirty = dirty;
        __jo_point_light_dynamic = dynamic;
        __jo_point_light_job_polygons = job;
        __jo_point_light_polygons = p;
        __jo_point_light_polygon_capacity = capacity;
    }
    p = &__jo_point_light_polygons[__jo_point_light_polygon_count];
    p->table = __jo_point_light_meshes[mesh]->data.attributes[k].gouraud_table;
    p->mesh = (unsigned char)mesh;
    // (its colors as they are in the copy of the tables: no light on it yet)
    table = &__jo_point_light_mesh_tables[mesh][(p->table - __jo_point_light_mesh_table_first[mesh]) * 4];
    for (j = 0; j < 4; ++j)
    {
        p->colors[j] = table[j];
        p->sum[j][0] = (int)(((unsigned int)(table[j] & 31) << 16) + JO_POINT_LIGHT_HALF_LEVEL);
        p->sum[j][1] = (int)(((unsigned int)((table[j] >> 5) & 31) << 16) + JO_POINT_LIGHT_HALF_LEVEL);
        p->sum[j][2] = (int)(((unsigned int)((table[j] >> 10) & 31) << 16) + JO_POINT_LIGHT_HALF_LEVEL);
    }
    __jo_3d_brightest_texel(&__jo_point_light_meshes[mesh]->data.attributes[k], p->top);
    for (j = 0; j < 3; ++j)
        p->top[j] = (unsigned char)JO_MIN(31, JO_POINT_LIGHT_GOURAUD_TOP - p->top[j]);
    jo_memset(p->dynamic, 0, sizeof(p->dynamic));
    p->detail = JO_POINT_LIGHT_NO_DETAIL;
    p->dirty = false;
    p->dynamic_lit = false;
    __jo_point_light_polygon_of[mesh][k] = (unsigned short)__jo_point_light_polygon_count;
    return (__jo_point_light_polygon_count++);
}

/** @brief The grid of a lit polygon (see JO_POINT_LIGHT_DETAIL): made the first time
 *  @param index Its index in __jo_point_light_polygons
 *  @param m Its mesh
 *  @param k Its polygon in the mesh
 *  @return false if out of memory
 */
static bool                         jo_point_light_polygon_detail(const int index, const int m, const int k)
{
    jo_point_light_polygon          *p;
    const jo_point_light            *l;
    jo_point_light_shade_grid       *grid;
    int                             n;
    int                             capacity;

    p = &__jo_point_light_polygons[index];
    if (p->detail != JO_POINT_LIGHT_NO_DETAIL)
        return (true);
    if (__jo_point_light_shade_grid_count >= JO_POINT_LIGHT_NO_DETAIL)
        return (false);
    if (__jo_point_light_shade_grid_count >= __jo_point_light_shade_grid_capacity)
    {
        capacity = __jo_point_light_shade_grid_capacity + JO_POINT_LIGHT_DETAIL_GROWTH;
        grid = (jo_point_light_shade_grid *)jo_malloc(capacity * (int)sizeof(jo_point_light_shade_grid));
        if (grid == JO_NULL)
            return (false);
        if (__jo_point_light_shade_grids != JO_NULL)
        {
            jo_memcpy(grid, __jo_point_light_shade_grids, (unsigned int)(__jo_point_light_shade_grid_count * (int)sizeof(jo_point_light_shade_grid)));
            jo_free(__jo_point_light_shade_grids);
        }
        __jo_point_light_shade_grids = grid;
        __jo_point_light_shade_grid_capacity = capacity;
    }
    p->detail = (unsigned short)__jo_point_light_shade_grid_count++;
    grid = &__jo_point_light_shade_grids[p->detail];
    grid->polygon = (unsigned short)index;
    grid->dirty = 1;
    grid->kept_parts = 0;
    grid->drawn = (unsigned short)(__jo_point_light_update_count - JO_POINT_LIGHT_DETAIL_DRAWN_UPDATES - 1);
    grid->mesh_polygon = (unsigned short)k;
    jo_memset(grid->sums, 0, sizeof(grid->sums));
    // (the lights already on it: their light in detail added at the intensity applied, see jo_point_light_apply())
    for (l = __jo_point_lights, n = 0; n < JO_MAX_POINT_LIGHTS; ++n, ++l)
    {
        const jo_point_light_entry  *e;
        int                         i;
        int                         j;

        if (l->entries == JO_NULL || l->applied[m] == 0)
            continue;
        for (i = 0, e = &l->entries[l->mesh_first[m]]; i < l->mesh_entries[m]; ++i, ++e)
            if (e->polygon == index && e->detail != JO_POINT_LIGHT_NO_DETAIL)
                for (j = 0; j < JO_POINT_LIGHT_DETAIL_POINTS; ++j)
                {
                    grid->sums[j][0] += l->details[e->detail][j] * l->applied_color[m][0] * l->applied[m];
                    grid->sums[j][1] += l->details[e->detail][j] * l->applied_color[m][1] * l->applied[m];
                    grid->sums[j][2] += l->details[e->detail][j] * l->applied_color[m][2] * l->applied[m];
                }
    }
    __jo_point_light_detail_of[m][k] = p->detail;
    ((jo_3d_mesh *)__jo_point_light_meshes[m])->data.attributes[k].sort |= JO_3D_LIGHT_IN_DETAIL;
    jo_point_light_touch(index);
    return (true);
}

/** @brief The points of the grid of a polygon in the order they are computed (see jo_point_light_entry_detail()): the
 *  middle and the middles of its edges, then the others */
#define JO_POINT_LIGHT_DETAIL_PROBES        (5)
static const unsigned char          __jo_point_light_detail_order[JO_POINT_LIGHT_DETAIL_POINTS] =
{
    12, 2, 14, 22, 10,
    0, 1, 3, 4, 5, 6, 7, 8, 9, 11, 13, 15, 16, 17, 18, 19, 20, 21, 23, 24
};
_Static_assert(JO_POINT_LIGHT_DETAIL == 4, "__jo_point_light_detail_order: a grid of 4 x 4 parts");

/** @brief The light of a light in the grid of a polygon (see JO_POINT_LIGHT_DETAIL): kept when it is too far from the light
 *  drawn from the corners (a lamp near the middle of a big polygon)
 *  @param l Light
 *  @param mesh Mesh
 *  @param k Polygon
 *  @param normal Its normal (unit vector x 256)
 *  @param seen The rays of the shadows of the points of the mesh (see jo_point_light_compute()), JO_NULL: none
 *  @param e The entry: its gains at the corners; its detail set (JO_POINT_LIGHT_NO_DETAIL: not kept)
 *  @return false if out of memory
 */
static bool                         jo_point_light_entry_detail(jo_point_light * const l, const jo_3d_mesh * const mesh, const int k,
                                                                const int * const normal, const signed char * const seen,
                                                                jo_point_light_entry * const e, bool * const needed)
{
    short                           residual[JO_POINT_LIGHT_DETAIL_POINTS];
    const unsigned short            *vertices;
    int                             corner[4][3];
    int                             corner_seen[4];
    jo_pos3D_fixed                  point;
    signed char                     point_seen;
    int                             d[4];
    int                             w[4];
    int                             most;
    int                             gain;
    int                             drawn;
    int                             i;
    int                             j;
    int                             g;
    int                             c;
    int                             p;
    bool                            lamp;
    void                            *details;
    int                             capacity;

    e->detail = JO_POINT_LIGHT_NO_DETAIL;
    *needed = false;
    vertices = mesh->data.polygons[k].vertices;
    // (a triangle, a polygon without texture: drawn as it is, see jo_3d_light_detail_level())
    if (vertices[2] == vertices[3] || !(mesh->data.attributes[k].sort & JO_3D_USE_TEXTURE))
        return (true);
    for (c = 0; c < 4; ++c)
    {
        corner[c][0] = jo_fixed2int(mesh->data.points[vertices[c]].x);
        corner[c][1] = jo_fixed2int(mesh->data.points[vertices[c]].y);
        corner[c][2] = jo_fixed2int(mesh->data.points[vertices[c]].z);
        // (the shadows: the rays of the corners; a corner out of reach has none: lit)
        corner_seen[c] = seen != JO_NULL && seen[vertices[c]] >= 0 ? seen[vertices[c]] : JO_POINT_LIGHT_SOFT_RAYS;
    }
    most = 0;
    jo_memset(residual, 0, sizeof(residual));
    // (the points of the grid but its corners (their light as it is): the middle and the middles of the edges first, the
    // others only when one of them is far from the light of the corners: most polygons have a light that doesn't change much)
    for (p = 0; p < JO_POINT_LIGHT_DETAIL_POINTS; ++p)
    {
        // (a light that moves: the middle and the middles of the edges only, the others from them, see below)
        if (p == JO_POINT_LIGHT_DETAIL_PROBES && l->coarse)
            break;
        g = __jo_point_light_detail_order[p];
        j = g / (JO_POINT_LIGHT_DETAIL + 1);
        i = g - j * (JO_POINT_LIGHT_DETAIL + 1);
        if ((i == 0 || i == JO_POINT_LIGHT_DETAIL) && (j == 0 || j == JO_POINT_LIGHT_DETAIL))
            continue;
        w[0] = (JO_POINT_LIGHT_DETAIL - i) * (JO_POINT_LIGHT_DETAIL - j);
        w[1] = i * (JO_POINT_LIGHT_DETAIL - j);
        w[2] = i * j;
        w[3] = (JO_POINT_LIGHT_DETAIL - i) * j;
        drawn = (e->gain[0] * w[0] + e->gain[1] * w[1] + e->gain[2] * w[2] + e->gain[3] * w[3]) / JO_POINT_LIGHT_DETAIL_WEIGHT;
        point.x = jo_int2fixed((corner[0][0] * w[0] + corner[1][0] * w[1] + corner[2][0] * w[2] + corner[3][0] * w[3]) /
                               JO_POINT_LIGHT_DETAIL_WEIGHT);
        point.y = jo_int2fixed((corner[0][1] * w[0] + corner[1][1] * w[1] + corner[2][1] * w[2] + corner[3][1] * w[3]) /
                               JO_POINT_LIGHT_DETAIL_WEIGHT);
        point.z = jo_int2fixed((corner[0][2] * w[0] + corner[1][2] * w[1] + corner[2][2] * w[2] + corner[3][2] * w[3]) /
                               JO_POINT_LIGHT_DETAIL_WEIGHT);
        // (the shadows: the rays of its corners (bilinear), not shot again)
        point_seen = (signed char)((corner_seen[0] * w[0] + corner_seen[1] * w[1] + corner_seen[2] * w[2] + corner_seen[3] * w[3] +
                                    JO_DIV_BY_2(JO_POINT_LIGHT_DETAIL_WEIGHT)) / JO_POINT_LIGHT_DETAIL_WEIGHT);
        gain = jo_point_light_reach(l, &point, seen != JO_NULL ? &point_seen : JO_NULL, d, &lamp);
        if (gain > 0 && !lamp)
            gain = (int)(((unsigned int)gain * (unsigned int)jo_point_light_facing(l, normal, d)) >> 8);
        gain = JO_CLAMP(JO_MIN(gain, 0xffff) - drawn, -JO_POINT_LIGHT_DETAIL_MAX, JO_POINT_LIGHT_DETAIL_MAX);
        residual[g] = (short)gain;
        most = JO_MAX(most, JO_ABS(gain));
    }
    if (most < JO_POINT_LIGHT_DETAIL_KEEP)
        return (true);
    // (the coarse grid of a light that moves: the other points between the middles (bilinear, the corners: 0))
    if (l->coarse)
        for (g = 0; g < JO_POINT_LIGHT_DETAIL_POINTS; ++g)
        {
            j = g / (JO_POINT_LIGHT_DETAIL + 1);
            i = g - j * (JO_POINT_LIGHT_DETAIL + 1);
            if ((i & 1) || (j & 1))
                residual[g] = (short)(((i & 1) && (j & 1)) ?
                                      (residual[g - JO_POINT_LIGHT_DETAIL - 2] + residual[g - JO_POINT_LIGHT_DETAIL] +
                                       residual[g + JO_POINT_LIGHT_DETAIL] + residual[g + JO_POINT_LIGHT_DETAIL + 2]) / 4 :
                                      ((i & 1) ? (residual[g - 1] + residual[g + 1]) / 2 :
                                       (residual[g - JO_POINT_LIGHT_DETAIL - 1] + residual[g + JO_POINT_LIGHT_DETAIL + 1]) / 2));
        }
    *needed = most >= JO_POINT_LIGHT_DETAIL_ERROR;
    if (l->detail_count >= JO_POINT_LIGHT_DETAIL_NEEDED)
        return (false);
    if (l->detail_count >= l->detail_capacity)
    {
        capacity = JO_MAX(JO_POINT_LIGHT_DETAIL_BLOCK, JO_MULT_BY_2(l->detail_capacity));
        details = jo_malloc(capacity * (int)sizeof(*l->details));
        if (details == JO_NULL)
            return (false);
        if (l->details != JO_NULL)
        {
            jo_memcpy(details, l->details, (unsigned int)(l->detail_count * (int)sizeof(*l->details)));
            jo_free(l->details);
        }
        l->details = (short (*)[JO_POINT_LIGHT_DETAIL_POINTS])details;
        l->detail_capacity = capacity;
    }
    jo_memcpy(l->details[l->detail_count], residual, sizeof(residual));
    e->detail = (unsigned short)l->detail_count++;
    return (true);
}

/** @brief The entries of a mesh: the polygons that a light lights weakly after the others (see jo_point_light.mesh_near),
 *  they are not read when they keep their light
 *  @param l Light
 *  @param m Mesh
 */
static void                         jo_point_light_sort_entries(jo_point_light * const l, const int m)
{
    jo_point_light_entry * const    entries = &l->entries[l->mesh_first[m]];
    jo_point_light_entry            entry;
    int                             near_count = 0;
    int                             i;

    for (i = 0; i < l->mesh_entries[m]; ++i)
    {
        entry = entries[i];
        if ((entry.gain[0] | entry.gain[1] | entry.gain[2] | entry.gain[3]) < JO_POINT_LIGHT_FAR_GAIN && entry.detail == JO_POINT_LIGHT_NO_DETAIL)
            continue;
        entries[i] = entries[near_count];
        entries[near_count++] = entry;
    }
    l->mesh_near[m] = (unsigned short)near_count;
}

/** @brief Compute the light of a light on the corners of the polygons of the meshes */
static void                         jo_point_light_compute_entries(jo_point_light * const l, const bool ahead);

static void                         jo_point_light_compute(jo_point_light * const l, const bool ahead)
{
    // (a dynamic light keeps nothing: see jo_point_light_dynamic_add())
    if (l->dynamic)
        return;
    jo_point_light_compute_entries(l, ahead);
}

/** @brief The light of the dynamic lights of the last update taken off the polygons */
static void                         jo_point_light_dynamic_clear(void)
{
    jo_point_light_polygon          *p;
    int                             k;

    for (k = 0; k < __jo_point_light_dynamic_count; ++k)
    {
        p = &__jo_point_light_polygons[__jo_point_light_dynamic[k]];
        p->dynamic[0] = 0;
        p->dynamic[1] = 0;
        p->dynamic[2] = 0;
        p->dynamic[3] = 0;
        p->dynamic_lit = false;
        jo_point_light_touch(__jo_point_light_dynamic[k]);
    }
    __jo_point_light_dynamic_count = 0;
}

/** @brief More room in the record of a dynamic light (the polygons it lights), false if out of memory: all the dynamic
 *  lights are computed again at the next update */
static bool                         jo_point_light_dynamic_grow(jo_point_light * const l)
{
    unsigned short                  *polygons;
    unsigned int                    (*values)[4];
    int                             capacity;

    capacity = l->dynamic_capacity + JO_POINT_LIGHT_DYNAMIC_GROWTH;
    polygons = (unsigned short *)jo_malloc(capacity * (int)sizeof(*polygons));
    values = (unsigned int (*)[4])jo_malloc(capacity * (int)sizeof(*values));
    if (polygons == JO_NULL || values == JO_NULL)
    {
        if (polygons != JO_NULL)
            jo_free(polygons);
        if (values != JO_NULL)
            jo_free(values);
        __jo_point_light_dynamic_stale = true;
        return (false);
    }
    if (l->dynamic_polygons != JO_NULL)
    {
        jo_memcpy(polygons, l->dynamic_polygons, (unsigned int)(l->dynamic_count * (int)sizeof(*polygons)));
        jo_memcpy(values, l->dynamic_values, (unsigned int)(l->dynamic_count * (int)sizeof(*values)));
        jo_free(l->dynamic_polygons);
        jo_free(l->dynamic_values);
    }
    l->dynamic_polygons = polygons;
    l->dynamic_values = values;
    l->dynamic_capacity = capacity;
    return (true);
}

/** @brief The light of a dynamic light taken off the polygons it lit when it was computed */
static void                         jo_point_light_dynamic_remove(jo_point_light * const l)
{
    jo_point_light_polygon          *p;
    const unsigned int              *values;
    int                             k;

    for (k = 0; k < l->dynamic_count; ++k)
    {
        p = &__jo_point_light_polygons[l->dynamic_polygons[k]];
        values = l->dynamic_values[k];
        p->dynamic[0] -= values[0];
        p->dynamic[1] -= values[1];
        p->dynamic[2] -= values[2];
        p->dynamic[3] -= values[3];
        jo_point_light_touch(l->dynamic_polygons[k]);
    }
    l->dynamic_count = 0;
}

/** @brief The light of a dynamic light taken off the polygons of a mesh (it is seen again: its light is computed again) */
static void                         jo_point_light_dynamic_remove_mesh(jo_point_light * const l, const int mesh)
{
    jo_point_light_polygon          *p;
    const unsigned int              *values;
    int                             count;
    int                             k;

    for (k = 0, count = 0; k < l->dynamic_count; ++k)
    {
        p = &__jo_point_light_polygons[l->dynamic_polygons[k]];
        values = l->dynamic_values[k];
        if (p->mesh != mesh)
        {
            l->dynamic_polygons[count] = l->dynamic_polygons[k];
            jo_memcpy(l->dynamic_values[count++], values, sizeof(l->dynamic_values[0]));
            continue;
        }
        p->dynamic[0] -= values[0];
        p->dynamic[1] -= values[1];
        p->dynamic[2] -= values[2];
        p->dynamic[3] -= values[3];
        jo_point_light_touch(l->dynamic_polygons[k]);
    }
    l->dynamic_count = count;
}

/** @brief The shadow of a box for a dynamic light, seen from above: behind the line between the 2 edges of the box that the
 *  light sees at its sides, between the 2 lines from the light through these edges. Three vectors (x, z) from the light: the
 *  product with the way to a point is how far in the shadow it is from each line (JO_POINT_LIGHT_SHADOW_SHIFT) */
typedef struct
{
    int                             side[2][2];
    int                             behind[2];
    int                             start;          // The product of behind with the line between the 2 edges
    int                             top;            // Heights of the box (world units, the top is the smallest)
    int                             bottom;
    bool                            above;          // The light over or under the box: no line at its sides
    bool                            level;          // The light between the heights of the box
    const jo_3d_light_box           *box;
}                                   jo_point_light_shadow;

/** @brief The edge of the shadow of a dynamic light: from lit to dark in this width (world units: about half of the size of the
 *  quads of a room, a sharper edge jumps from a corner to the next one when the light moves) */
#define JO_POINT_LIGHT_SHADOW_WIDTH         (2 * JO_POINT_LIGHT_SOFT_SIZE)
/** @brief All the light stopped, and the fraction bits of the vectors of a shadow */
#define JO_POINT_LIGHT_SHADOW_FULL          (256)
#define JO_POINT_LIGHT_SHADOW_SHIFT         (8)
/** @brief The boxes of the shadows of a dynamic light (the first ones in its reach) */
#define JO_POINT_LIGHT_SHADOW_BOXES         (16)

static const jo_3d_light_box        *__jo_point_light_boxes = JO_NULL;
static int                          __jo_point_light_box_count = 0;
static jo_point_light_shadow        __jo_point_light_shadows[JO_POINT_LIGHT_SHADOW_BOXES];

/** @brief A dynamic light and the points of the mesh it is added to (see jo_point_light_dynamic_add()) */
typedef struct
{
    int                             shadow_count;   // Of __jo_point_light_shadows
    const jo_pos3D_fixed            *points;
    unsigned short                  *stamps;        // The points computed for this mesh have its stamp
    unsigned int                    *lights;        // Their light
    unsigned int                    stamp;
    int                             x;
    int                             y;
    int                             z;
    unsigned int                    squared;        // The distance squared from which its light is 0
    unsigned int                    inverse;        // 2^32 / its reach squared
    unsigned int                    color[3];
    int                             reach;          // The distance from which its light is 0
    int                             mesh;
    jo_point_light                  *light;
}                                   jo_point_light_dynamic_source;

/** @brief A vector (x, z) at the length of the vectors of a shadow: a product of JO_POINT_LIGHT_SHADOW_FULL at
 *  JO_POINT_LIGHT_SHADOW_WIDTH from its line
 *  @param sign 1 or -1: turned around
 */
static void                         jo_point_light_shadow_vector(int * const out, const int x, const int z, const int sign)
{
    const int                       scale = JO_POINT_LIGHT_SHADOW_FULL << JO_POINT_LIGHT_SHADOW_SHIFT;
    const int                       root = (int)jo_sqrt((unsigned int)(x * x + z * z));
    const int                       length = JO_MAX(1, root);

    out[0] = sign * jo_int_div(x * (scale / JO_POINT_LIGHT_SHADOW_WIDTH), length);
    out[1] = sign * jo_int_div(z * (scale / JO_POINT_LIGHT_SHADOW_WIDTH), length);
}

/** @brief The shadows of the boxes in the reach of a dynamic light
 *  @param s Light (its place, its reach)
 *  @return Number of shadows (__jo_point_light_shadows)
 */
static int                          jo_point_light_find_shadows(const jo_point_light_dynamic_source * const s)
{
    const jo_3d_light_box           *box = __jo_point_light_boxes;
    const jo_3d_light_box * const   end = box + __jo_point_light_box_count;
    jo_point_light_shadow           *shadow = __jo_point_light_shadows;
    int                             left[2];
    int                             right[2];
    int                             x;
    int                             y;
    int                             z;
    int                             half_x;
    int                             half_z;
    int                             half_y;
    int                             corner_x;
    int                             corner_z;
    int                             k;

    for (; box != end && shadow != __jo_point_light_shadows + JO_POINT_LIGHT_SHADOW_BOXES; ++box)
    {
        x = jo_fixed2int(box->center.x) - s->x;
        y = jo_fixed2int(box->center.y);
        z = jo_fixed2int(box->center.z) - s->z;
        half_x = jo_fixed2int(box->half_size.x);
        half_y = jo_fixed2int(box->half_size.y);
        half_z = jo_fixed2int(box->half_size.z);
        if (JO_ABS(x) > s->reach + half_x || JO_ABS(z) > s->reach + half_z || JO_ABS(y - s->y) > s->reach + half_y)
            continue;
        shadow->box = box;
        shadow->top = y - half_y;
        shadow->bottom = y + half_y;
        shadow->level = s->y >= shadow->top && s->y <= shadow->bottom;
        shadow->above = JO_ABS(x) <= half_x && JO_ABS(z) <= half_z;
        if (shadow->above)
        {
            // (a light in the box: its own box, no shadow)
            shadow += shadow->level ? 0 : 1;
            continue;
        }
        // (the corners the farthest to the left and to the right, seen from the light)
        left[0] = right[0] = x - half_x;
        left[1] = right[1] = z - half_z;
        for (k = 1; k < 4; ++k)
        {
            corner_x = (k & 1) ? x + half_x : x - half_x;
            corner_z = (k & 2) ? z + half_z : z - half_z;
            if (left[0] * corner_z - left[1] * corner_x > 0)
            {
                left[0] = corner_x;
                left[1] = corner_z;
            }
            if (right[0] * corner_z - right[1] * corner_x < 0)
            {
                right[0] = corner_x;
                right[1] = corner_z;
            }
        }
        jo_point_light_shadow_vector(shadow->side[0], left[1], -left[0], 1);
        jo_point_light_shadow_vector(shadow->side[1], right[1], -right[0], -1);
        jo_point_light_shadow_vector(shadow->behind, left[1] - right[1], right[0] - left[0], 1);
        // (dark sooner behind the box than at its sides: its foot is in its shadow)
        shadow->behind[0] = JO_MULT_BY_2(shadow->behind[0]);
        shadow->behind[1] = JO_MULT_BY_2(shadow->behind[1]);
        shadow->start = shadow->behind[0] * left[0] + shadow->behind[1] * left[1];
        if (shadow->start < 0)
        {
            shadow->behind[0] = -shadow->behind[0];
            shadow->behind[1] = -shadow->behind[1];
            shadow->start = -shadow->start;
        }
        ++shadow;
    }
    return ((int)(shadow - __jo_point_light_shadows));
}

/** @brief The part of a dynamic light that the boxes let through to a point
 *  @param s Light
 *  @param point Point
 *  @param dx Its way from the light (world units)
 *  @param dz Its way from the light
 *  @return 0 (in the shadow) to JO_POINT_LIGHT_SHADOW_FULL
 */
static __attribute__((noinline)) unsigned int   jo_point_light_through(const jo_point_light_dynamic_source * const s, const jo_pos3D_fixed * const point,
                                                                       const int dx, const int dz)
{
    const jo_point_light_shadow     *shadow = __jo_point_light_shadows;
    const jo_point_light_shadow * const end = shadow + s->shadow_count;
    const int                       y = jo_fixed2int(point->y);
    jo_pos3D_fixed                  way;
    int                             through = JO_POINT_LIGHT_SHADOW_FULL;
    int                             dark;
    int                             side;

    for (; shadow != end; ++shadow)
    {
        dark = JO_POINT_LIGHT_SHADOW_FULL;
        if (!shadow->above)
        {
            dark = shadow->behind[0] * dx + shadow->behind[1] * dz - shadow->start;
            if (dark <= 0)
                continue;
            // (the middle of the edge of the shadow on its line)
            side = shadow->side[0][0] * dx + shadow->side[0][1] * dz + ((JO_POINT_LIGHT_SHADOW_FULL / 2) << JO_POINT_LIGHT_SHADOW_SHIFT);
            if (side <= 0)
                continue;
            dark = JO_MIN(dark, side);
            side = shadow->side[1][0] * dx + shadow->side[1][1] * dz + ((JO_POINT_LIGHT_SHADOW_FULL / 2) << JO_POINT_LIGHT_SHADOW_SHIFT);
            if (side <= 0)
                continue;
            dark = JO_MIN(JO_MIN(dark, side) >> JO_POINT_LIGHT_SHADOW_SHIFT, JO_POINT_LIGHT_SHADOW_FULL);
        }
        // (the ray may pass over or under the box)
        if (!shadow->level || y < shadow->top || y > shadow->bottom)
        {
            way.x = point->x - s->light->position.x;
            way.y = point->y - s->light->position.y;
            way.z = point->z - s->light->position.z;
            if (!jo_3d_ray_box_hit(&s->light->position, &way, JO_FIXED_1, &shadow->box->center, &shadow->box->half_size))
                continue;
        }
        through = JO_DIV_BY_256(through * (JO_POINT_LIGHT_SHADOW_FULL - dark));
        if (through == 0)
            break;
    }
    return ((unsigned int)through);
}

/** @brief The light of a dynamic light on a point (red, green and blue packed, see JO_POINT_LIGHT_DYNAMIC_BITS)
 *  @param s Light
 *  @param point Point
 */
static __attribute__((noinline)) unsigned int   jo_point_light_dynamic_point(const jo_point_light_dynamic_source * const s, const jo_pos3D_fixed * const point)
{
    const int                       dx = jo_fixed2int(point->x) - s->x;
    const int                       dy = jo_fixed2int(point->y) - s->y;
    const int                       dz = jo_fixed2int(point->z) - s->z;
    unsigned int                    q = (unsigned int)(dx * dx + dy * dy + dz * dz);

    if (q >= s->squared)
        return (0);
    // (1 - distance^2 / reach^2, x 256, squared: the high word of a 64 bits product)
    q = 256 - (unsigned int)(((unsigned long long)(q << 8) * s->inverse) >> 32);
    q = (q * q) >> 8;
    if (s->shadow_count != 0)
        q = (q * jo_point_light_through(s, point, dx, dz)) >> 8;
    return (JO_MIN((s->color[0] * q) >> 10, JO_POINT_LIGHT_DYNAMIC_MAX) |
            (JO_MIN((s->color[1] * q) >> 10, JO_POINT_LIGHT_DYNAMIC_MAX) << JO_POINT_LIGHT_DYNAMIC_BITS) |
            (JO_MIN((s->color[2] * q) >> 10, JO_POINT_LIGHT_DYNAMIC_MAX) << (2 * JO_POINT_LIGHT_DYNAMIC_BITS)));
}

/** @brief The light of a dynamic light on the corners of a polygon, computed once for each point of a mesh
 *  @param s Light
 *  @param vertices Its 4 vertices
 *  @param values Output: the light on each corner
 *  @return All the values together (0: not lit)
 *  @remarks Not inlined: in the loop on the polygons, the compiler kept nothing in registers
 */
static __attribute__((noinline)) unsigned int   jo_point_light_dynamic_corners(const jo_point_light_dynamic_source * const s,
                                                                               const unsigned short *vertices, unsigned int *values)
{
    unsigned short * const          stamps = s->stamps;
    unsigned int * const            lights = s->lights;
    const unsigned int              stamp = s->stamp;
    const unsigned int * const      end = values + 4;
    unsigned int                    any = 0;
    unsigned int                    vertex;

    do
    {
        vertex = *vertices++;
        if (stamps[vertex] != stamp)
        {
            stamps[vertex] = (unsigned short)stamp;
            lights[vertex] = jo_point_light_dynamic_point(s, &s->points[vertex]);
        }
        any |= *values++ = lights[vertex];
    }
    while (values != end);
    return (any);
}

/** @brief The distance squared from which the light of a dynamic light is 0 in the unit it is kept in, before its reach: its
 *  last polygons are not computed for nothing
 *  @param squared Its reach squared
 *  @param brightest The biggest component of its color
 *  @return Distance squared, 0: no light at all
 */
static unsigned int                 jo_point_light_dynamic_limit(const unsigned int squared, const unsigned int brightest)
{
    unsigned int                    q;
    unsigned int                    step;

    // (the light is brightest x (q^2 >> 8) >> 10, see jo_point_light_dynamic_point(): the biggest q that gives 0)
    for (JO_ZERO(q), step = 256; step != 0; step >>= 1)
        if (((brightest * (((q + step) * (q + step)) >> 8)) >> 10) == 0)
            q += step;
    return (q >= 256 ? 0 : JO_MIN(squared, ((squared >> 8) + 1) * (256 - q)));
}

/** @brief The light of a dynamic light added to a polygon in its reach
 *  @param s Light
 *  @param shape The polygon
 */
static __attribute__((noinline)) void   jo_point_light_dynamic_polygon(const jo_point_light_dynamic_source * const s, const jo_point_light_shape * const shape)
{
    jo_point_light * const          l = s->light;
    jo_point_light_polygon          *p;
    unsigned int                    *record;
    unsigned int                    values[4];
    int                             index;

    if (jo_point_light_dynamic_corners(s, __jo_point_light_meshes[s->mesh]->data.polygons[shape->polygon].vertices, values) == 0 ||
        (index = jo_point_light_polygon_index(s->mesh, shape->polygon)) < 0)
        return;
    p = &__jo_point_light_polygons[index];
    p->dynamic[0] += values[0];
    p->dynamic[1] += values[1];
    p->dynamic[2] += values[2];
    p->dynamic[3] += values[3];
    if (!p->dynamic_lit)
    {
        p->dynamic_lit = true;
        __jo_point_light_dynamic[__jo_point_light_dynamic_count++] = (unsigned short)index;
    }
    jo_point_light_touch(index);
    if (__jo_point_light_dynamic_turns == 1 || (l->dynamic_count >= l->dynamic_capacity && !jo_point_light_dynamic_grow(l)))
        return;
    l->dynamic_polygons[l->dynamic_count] = (unsigned short)index;
    record = l->dynamic_values[l->dynamic_count++];
    record[0] = values[0];
    record[1] = values[1];
    record[2] = values[2];
    record[3] = values[3];
}

/** @brief The light of a dynamic light added to the polygons of some cells of the grid of a mesh, one after the other
 *  @param s Light
 *  @param shape The first polygon of the first cell
 *  @param end The end of the last cell
 */
static __attribute__((noinline)) void   jo_point_light_dynamic_cells(const jo_point_light_dynamic_source * const s, const jo_point_light_shape *shape,
                                                                     const jo_point_light_shape * const end)
{
    const jo_3d_polygon_attribute * const   attributes = __jo_point_light_meshes[s->mesh]->data.attributes;
    int                             dx;
    int                             dy;
    int                             dz;
    int                             limit;

    for (; shape != end; ++shape)
    {
        // (the height first: the cells are chosen by x and z)
        limit = s->reach + shape->radius;
        dy = s->y - shape->center[1];
        if (JO_ABS(dy) > limit)
            continue;
        dx = s->x - shape->center[0];
        if (JO_ABS(dx) > limit)
            continue;
        dz = s->z - shape->center[2];
        if (JO_ABS(dz) > limit || dx * dx + dy * dy + dz * dz > limit * limit)
            continue;
        // (a face of one plane turned away from the light: the way from its middle to the light along its normal, the
        // normal of a shape goes behind its face)
        if (dx * shape->normal[0] + dy * shape->normal[1] + dz * shape->normal[2] >= 0 &&
            attributes[shape->polygon].plane == JO_3D_SINGLE_PLANE)
            continue;
        jo_point_light_dynamic_polygon(s, shape);
    }
}

/** @brief The light of a dynamic light added to the corners in its reach, on the meshes seen: strength x (1 - distance^2 /
 *  reach^2)^2 (reach: 2 x its radius; at its radius about half of its strength, like the other lights), computed once for
 *  each point of a mesh. No division per polygon, no ray: the faces turned away from it are not lit
 *  @param l Light
 *  @param first The first mesh
 *  @param last The last mesh
 */
static void                         jo_point_light_dynamic_add(jo_point_light * const l, const int first, const int last)
{
    jo_point_light_dynamic_source   source;
    const jo_point_light_grid       *grid;
    const jo_point_light_shape      *shapes;
    const unsigned short            *start;
    unsigned int                    squared;
    int                             level;
    int                             limit;
    int                             cx0;
    int                             cz0;
    int                             cx1;
    int                             cz1;
    int                             cz;
    int                             m;

    level = (l->strength * jo_point_light_intensity(l)) >> 8;
    source.color[0] = (unsigned int)(level * l->r) >> 8;
    source.color[1] = (unsigned int)(level * l->g) >> 8;
    source.color[2] = (unsigned int)(level * l->b) >> 8;
    source.reach = JO_MAX(JO_POINT_LIGHT_DYNAMIC_REACH_MIN, JO_MIN(l->radius * JO_POINT_LIGHT_DYNAMIC_RANGE, JO_POINT_LIGHT_DYNAMIC_REACH_MAX));
    squared = (unsigned int)(source.reach * source.reach);
    source.squared = jo_point_light_dynamic_limit(squared, JO_MAX(source.color[0], JO_MAX(source.color[1], source.color[2])));
    if (source.squared == 0)
        return;
    // (the divider of the CPU: squared is from 17 x 17 to 4095 x 4095)
    source.inverse = jo_uint_div(0xffffffffu, squared);
    limit = (int)jo_sqrt(source.squared) + 1;
    source.reach = JO_MIN(source.reach, limit);
    source.x = jo_fixed2int(l->position.x);
    source.y = jo_fixed2int(l->position.y);
    source.z = jo_fixed2int(l->position.z);
    source.light = l;
    source.shadow_count = l->dynamic_shadows ? jo_point_light_find_shadows(&source) : 0;
    for (m = first; m <= last; ++m)
    {
        if (!__jo_point_light_mesh_seen[m])
            continue;
        limit = source.reach + __jo_point_light_mesh_radius[m];
        if (JO_ABS(jo_fixed2int(__jo_point_light_mesh_center[m].x) - source.x) > limit ||
            JO_ABS(jo_fixed2int(__jo_point_light_mesh_center[m].y) - source.y) > limit ||
            JO_ABS(jo_fixed2int(__jo_point_light_mesh_center[m].z) - source.z) > limit)
            continue;
        if (++__jo_point_light_compute_stamp >= 0x7fff)
        {
            __jo_point_light_compute_stamp = 1;
            jo_memset(__jo_point_light_point_stamp, 0, __jo_point_light_point_capacity * (int)sizeof(unsigned short));
        }
        source.mesh = m;
        source.stamp = (unsigned int)__jo_point_light_compute_stamp << 1;
        source.stamps = __jo_point_light_point_stamp;
        source.lights = (unsigned int *)__jo_point_light_point_reach;
        source.points = __jo_point_light_meshes[m]->data.points;
        shapes = __jo_point_light_shapes[m];
        grid = &__jo_point_light_grids[m];
        limit = source.reach + grid->radius;
        jo_point_light_cell_of(grid, source.x - limit, source.z - limit, &cx0, &cz0);
        jo_point_light_cell_of(grid, source.x + limit, source.z + limit, &cx1, &cz1);
        // (the cells of a row are one after the other in the memory)
        for (cz = cz0, start = &grid->start[cz0 * grid->nx]; cz <= cz1; ++cz, start += grid->nx)
            jo_point_light_dynamic_cells(&source, &shapes[start[cx0]], &shapes[start[cx1 + 1]]);
    }
}

/** @brief A number that changes when the place, the color or the intensity of a dynamic light changes, 0: not a dynamic
 *  light now */
static unsigned int                 jo_point_light_dynamic_signature(const jo_point_light * const l, const int k)
{
    if (!l->used || !l->dynamic)
        return (0);
    return (((unsigned int)l->position.x ^ (((unsigned int)l->position.y << 16) | ((unsigned int)l->position.y >> 16)) ^ ((unsigned int)l->position.z << 8) ^
             (unsigned int)(l->r + (l->g << 8) + (l->b << 16)) ^ (unsigned int)(l->radius * l->strength + jo_point_light_intensity(l) + k)) | 1);
}

/** @brief A number that changes when the lights are switched on or off, a mesh is added or (in one turn) a mesh seen
 *  changes */
static unsigned int                 jo_point_light_dynamic_meshes_signature(void)
{
    unsigned int                    signature;
    int                             k;

    signature = (unsigned int)__jo_point_lights_on * JO_POINT_LIGHT_SIGNATURE_STEP + (unsigned int)__jo_point_light_mesh_count;
    if (__jo_point_light_dynamic_turns == 1)
        for (k = 0; k < __jo_point_light_mesh_count; ++k)
            signature = signature * JO_POINT_LIGHT_SIGNATURE_STEP + (__jo_point_light_mesh_seen[k] ? 1 : 0);
    return (signature);
}

/** @brief The meshes seen again since the last update (in turns): the light of the dynamic lights on them computed now */
static void                         jo_point_light_dynamic_seen_again(void)
{
    jo_point_light                  *l;
    int                             m;
    int                             k;

    for (m = 0; m < __jo_point_light_mesh_count; ++m)
    {
        if (__jo_point_light_mesh_seen[m] && !__jo_point_light_dynamic_seen[m])
            for (k = 0, l = __jo_point_lights; k < JO_MAX_POINT_LIGHTS; ++k, ++l)
            {
                jo_point_light_dynamic_remove_mesh(l, m);
                if (l->dynamic_signature != 0)
                    jo_point_light_dynamic_add(l, m, m);
            }
        __jo_point_light_dynamic_seen[m] = __jo_point_light_mesh_seen[m];
    }
}

/** @brief A dynamic light computed again: its light of the last time taken off, its light now added */
static void                         jo_point_light_dynamic_compute(jo_point_light * const l, const unsigned int signature)
{
    jo_point_light_dynamic_remove(l);
    l->dynamic_signature = signature;
    l->dynamic_wait = 0;
    if (signature != 0)
        jo_point_light_dynamic_add(l, 0, __jo_point_light_mesh_count - 1);
}

/** @brief The dynamic lights (see jo_3d_point_light_set_dynamic()) that changed computed again, about one of them in
 *  __jo_point_light_dynamic_turns at each update (the ones that waited the most). In one turn: all of them when one of
 *  them or a mesh seen changed */
static void                         jo_point_light_dynamic_update(void)
{
    jo_point_light                  *l;
    jo_point_light                  *best;
    unsigned int                    signature;
    int                             changed;
    int                             computed;
    int                             k;

    signature = jo_point_light_dynamic_meshes_signature();
    // (in one turn: a change of any of them, all of them computed again without their records)
    if (__jo_point_light_dynamic_turns == 1)
        for (k = 0, l = __jo_point_lights; k < JO_MAX_POINT_LIGHTS; ++k, ++l)
            signature = signature * JO_POINT_LIGHT_SIGNATURE_STEP + jo_point_light_dynamic_signature(l, k);
    if (signature != __jo_point_light_dynamic_last || __jo_point_light_dynamic_stale)
    {
        __jo_point_light_dynamic_last = signature;
        __jo_point_light_dynamic_stale = false;
        jo_point_light_dynamic_clear();
        for (k = 0, l = __jo_point_lights; k < JO_MAX_POINT_LIGHTS; ++k, ++l)
        {
            l->dynamic_count = 0;
            jo_point_light_dynamic_compute(l, jo_point_light_dynamic_signature(l, k));
        }
        jo_memcpy(__jo_point_light_dynamic_seen, __jo_point_light_mesh_seen, (unsigned int)__jo_point_light_mesh_count * sizeof(bool));
        return;
    }
    if (__jo_point_light_dynamic_turns == 1)
        return;
    jo_point_light_dynamic_seen_again();
    changed = 0;
    for (k = 0, l = __jo_point_lights; k < JO_MAX_POINT_LIGHTS; ++k, ++l)
        if (jo_point_light_dynamic_signature(l, k) != l->dynamic_signature)
            ++changed;
    for (computed = 0; changed > 0; changed -= __jo_point_light_dynamic_turns)
    {
        best = JO_NULL;
        for (k = 0, l = __jo_point_lights; k < JO_MAX_POINT_LIGHTS; ++k, ++l)
            if (jo_point_light_dynamic_signature(l, k) != l->dynamic_signature && (best == JO_NULL || l->dynamic_wait > best->dynamic_wait))
            {
                best = l;
                computed = k;
            }
        jo_point_light_dynamic_compute(best, jo_point_light_dynamic_signature(best, computed));
    }
    for (k = 0, l = __jo_point_lights; k < JO_MAX_POINT_LIGHTS; ++k, ++l)
        if (jo_point_light_dynamic_signature(l, k) != l->dynamic_signature)
            ++l->dynamic_wait;
}

void                                jo_3d_point_lights_set_dynamic_turns(const int turns)
{
    if (JO_MAX(turns, 1) == __jo_point_light_dynamic_turns)
        return;
    __jo_point_light_dynamic_turns = JO_MAX(turns, 1);
    __jo_point_light_dynamic_stale = true;
}

void                                jo_3d_point_lights_set_shadow_boxes(const jo_3d_light_box * const boxes, const int count)
{
    __jo_point_light_boxes = boxes;
    __jo_point_light_box_count = boxes == JO_NULL ? 0 : count;
    __jo_point_light_dynamic_stale = true;
}

void                                jo_3d_point_light_set_dynamic_shadows(const int id, const bool shadows)
{
    jo_point_light                  *l;

    if ((l = jo_point_light_get(id)) == JO_NULL || l->dynamic_shadows == shadows)
        return;
    l->dynamic_shadows = shadows;
    __jo_point_light_dynamic_stale = true;
}

void                                jo_3d_point_light_set_dynamic(const int id, const bool dynamic)
{
    jo_point_light                  *l;

    if ((l = jo_point_light_get(id)) == JO_NULL || l->dynamic == dynamic)
        return;
    // (its light kept on the polygons taken off; back to a light computed once: computed at the next update)
    if (dynamic)
        jo_point_light_remove(l);
    l->dynamic = dynamic;
    l->computed = false;
    l->prepared = false;
    l->urgent = !dynamic;
    __jo_point_light_dynamic_stale = true;
    jo_point_light_changed();
}

/** @brief The entries of a light computed (see jo_point_light_compute()) */
static void                         jo_point_light_compute_entries(jo_point_light * const l, const bool ahead)
{
    const jo_3d_mesh                *mesh;
    const jo_point_light_shape      *shape;
    const jo_point_light_shape      *end;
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
    int                             cz;
    int                             x0;
    int                             z0;
    int                             x1;
    int                             z1;
    int                             sines_x;
    int                             sines_z;
    unsigned int                    sine;
    bool                            lamp;
    bool                            needed;
    signed char                     *seen;

    // (the entries of the last compute: their memory used again. Freed and grown by 128 at each compute, a light that moves
    // at each frame copied its entries again and again)
    l->entry_count = 0;
    l->detail_count = 0;
    l->computed = true;
    l->urgent = false;
    l->partial = false;
    capacity = l->entry_capacity;
    range = l->radius * JO_POINT_LIGHT_RANGE;
    JO_ZERO(sines_x);
    JO_ZERO(sines_z);
    if (l->spot)
    {
        sine = jo_point_light_sine(l->cos_outer);
        sines_x = (int)(jo_point_light_sine(l->direction[0]) * sine);
        sines_z = (int)(jo_point_light_sine(l->direction[2]) * sine);
    }
    x0 = jo_fixed2int(l->position.x) - jo_point_light_axis_reach(l, range, -l->direction[0], sines_x);
    x1 = jo_fixed2int(l->position.x) + jo_point_light_axis_reach(l, range, l->direction[0], sines_x);
    z0 = jo_fixed2int(l->position.z) - jo_point_light_axis_reach(l, range, -l->direction[2], sines_z);
    z1 = jo_fixed2int(l->position.z) + jo_point_light_axis_reach(l, range, l->direction[2], sines_z);
    // (all the meshes first: out of memory, the loop stops, the next meshes have no entries)
    for (m = 0; m < __jo_point_light_mesh_count; ++m)
    {
        // (ahead: the light of the last computation is still on the polygons)
        if (!ahead)
            l->applied[m] = l->applied_far[m] = 0;
        l->mesh_first[m] = 0;
        l->mesh_entries[m] = 0;
        l->mesh_near[m] = 0;
    }
    for (m = 0; m < __jo_point_light_mesh_count; ++m)
    {
        if (!ahead)
            l->applied[m] = l->applied_far[m] = 0;
        l->mesh_first[m] = (unsigned short)l->entry_count;
        l->mesh_entries[m] = 0;
        l->mesh_near[m] = 0;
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
        jo_point_light_cell_of(grid, x0 - grid->radius, z0 - grid->radius, &cx0, &cz0);
        jo_point_light_cell_of(grid, x1 + grid->radius, z1 + grid->radius, &cx1, &cz1);
        // (the cells of a row are one after the other in the memory)
        for (cz = cz0; cz <= cz1; ++cz)
        {
            shape = &__jo_point_light_shapes[m][grid->start[cz * grid->nx + cx0]];
            end = &__jo_point_light_shapes[m][grid->start[cz * grid->nx + cx1 + 1]];
            for (; (shape = jo_point_light_next_lit(l, shape, end, range)) != end; ++shape)
            {
                k = shape->polygon;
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
                // (its light in detail: its grid made when the light of a lamp is too far from the light of its corners; a
                // polygon whose corners are out of reach too, a lamp near its middle)
                entry.detail = JO_POINT_LIGHT_NO_DETAIL;
                needed = false;
                if (__jo_point_light_mesh_detail_on[m] && jo_point_light_detail_near(l, shape))
                    jo_point_light_entry_detail(l, mesh, k, normal, seen, &entry, &needed);
                if (!lit && entry.detail == JO_POINT_LIGHT_NO_DETAIL)
                    continue;
                if (ahead)
                {
                    // (nothing of the polygons changes while they are drawn: see jo_point_light_put_ahead())
                    entry.polygon = (unsigned short)k;
                    if (needed && entry.detail != JO_POINT_LIGHT_NO_DETAIL)
                        entry.detail |= JO_POINT_LIGHT_DETAIL_NEEDED;
                }
                else
                {
                    if ((index = jo_point_light_polygon_index(m, k)) < 0)
                        continue;
                    entry.polygon = (unsigned short)index;
                    if (needed)
                        jo_point_light_polygon_detail(index, m, k);
                }
                if (l->entry_count >= capacity)
                {
                    capacity = JO_MAX(128, capacity * 2);
                    entries = (jo_point_light_entry *)jo_malloc(capacity * (int)sizeof(*entries));
                    if (entries == JO_NULL)
                    {
                        jo_point_light_sort_entries(l, m);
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
        }
        jo_point_light_sort_entries(l, m);
        if (seen != JO_NULL)
            jo_free(seen);
    }
}

/** @brief Exchange the entries of a light and the ones computed ahead
 *  @param l Light
 */
static void                         jo_point_light_swap_ahead(jo_point_light * const l)
{
    jo_point_light_ahead            a;
    int                             m;

    a.entries = l->entries;
    a.entry_count = l->entry_count;
    a.entry_capacity = l->entry_capacity;
    a.details = l->details;
    a.detail_count = l->detail_count;
    a.detail_capacity = l->detail_capacity;
    l->entries = l->ahead.entries;
    l->entry_count = l->ahead.entry_count;
    l->entry_capacity = l->ahead.entry_capacity;
    l->details = l->ahead.details;
    l->detail_count = l->ahead.detail_count;
    l->detail_capacity = l->ahead.detail_capacity;
    l->ahead.entries = a.entries;
    l->ahead.entry_count = a.entry_count;
    l->ahead.entry_capacity = a.entry_capacity;
    l->ahead.details = a.details;
    l->ahead.detail_count = a.detail_count;
    l->ahead.detail_capacity = a.detail_capacity;
    for (m = 0; m < __jo_point_light_mesh_count; ++m)
    {
        a.mesh_first[0] = l->mesh_first[m];
        a.mesh_entries[0] = l->mesh_entries[m];
        a.mesh_near[0] = l->mesh_near[m];
        l->mesh_first[m] = l->ahead.mesh_first[m];
        l->mesh_entries[m] = l->ahead.mesh_entries[m];
        l->mesh_near[m] = l->ahead.mesh_near[m];
        l->ahead.mesh_first[m] = a.mesh_first[0];
        l->ahead.mesh_entries[m] = a.mesh_entries[0];
        l->ahead.mesh_near[m] = a.mesh_near[0];
    }
}

/** @brief The light of a light computed ahead becomes its light (its old light is removed already): its entries get
 *  their polygons, the polygons their grids (what jo_point_light_compute() does when it is not ahead)
 *  @param l Light
 */
static void                         jo_point_light_put_ahead(jo_point_light * const l)
{
    jo_point_light_entry            *e;
    int                             m;
    int                             i;
    int                             k;
    int                             index;

    jo_point_light_swap_ahead(l);
    l->prepared = false;
    for (m = 0; m < __jo_point_light_mesh_count; ++m)
        for (i = 0, e = &l->entries[l->mesh_first[m]]; i < l->mesh_entries[m]; ++i, ++e)
        {
            k = e->polygon;
            if ((index = jo_point_light_polygon_index(m, k)) < 0)
            {
                // (out of memory: the entries left have no polygon, they are dropped)
                l->mesh_entries[m] = (unsigned short)i;
                l->mesh_near[m] = JO_MIN(l->mesh_near[m], l->mesh_entries[m]);
                while (++m < __jo_point_light_mesh_count)
                    l->mesh_entries[m] = l->mesh_near[m] = 0;
                return;
            }
            e->polygon = (unsigned short)index;
            if (e->detail != JO_POINT_LIGHT_NO_DETAIL && (e->detail & JO_POINT_LIGHT_DETAIL_NEEDED))
            {
                e->detail &= (unsigned short)~JO_POINT_LIGHT_DETAIL_NEEDED;
                jo_point_light_polygon_detail(index, m, k);
            }
        }
}

void                                jo_3d_point_lights_prepare(void)
{
    jo_point_light                  *l;
    int                             i;
    int                             k;
    int                             work;
    int                             cost;
    int                             next;

    __jo_point_light_prepares = true;
    work = 0;
    next = -1;
    for (i = 0; i < JO_MAX_POINT_LIGHTS; ++i)
    {
        k = __jo_point_light_prepare_first + i;
        if (k >= JO_MAX_POINT_LIGHTS)
            k -= JO_MAX_POINT_LIGHTS;
        l = &__jo_point_lights[k];
        // (a light prepared already waits for the update; a light added, a mesh added or seen again: computed by the update)
        if (!l->used || l->dynamic || l->prepared || l->urgent || (l->computed && !l->coarse))
            continue;
        cost = l->entry_count * JO_POINT_LIGHT_COMPUTE_WORK;
        if (work != 0 && work + cost > __jo_point_light_update_work)
        {
            if (next < 0)
                next = k;
            continue;
        }
        work += JO_MAX(cost, 1);
        l->coarse = !l->computed && l->moving;
        l->moving = !l->computed;
        // (computed in the entries ahead: its light on the polygons keeps its entries until the update)
        jo_point_light_swap_ahead(l);
        jo_point_light_compute(l, true);
        jo_point_light_swap_ahead(l);
        l->prepared = true;
    }
    __jo_point_light_prepare_first = JO_MAX(next, 0);
}

/** @brief The intensity or the color of a light is not the one in the sums of the polygons of a mesh seen
 *  @param l Light
 *  @param late Set to false when the mesh has none of its light yet (a mesh seen again, a light switched on)
 */
static bool                         jo_point_light_changed_on_meshes(const jo_point_light * const l, bool * const late)
{
    int                             m;
    int                             intensity;
    bool                            changed;

    if (l->entries == JO_NULL)
        return (false);
    intensity = jo_point_light_intensity(l);
    changed = false;
    for (m = 0; m < __jo_point_light_mesh_count; ++m)
        if (__jo_point_light_mesh_seen[m] && l->mesh_entries[m] != 0 &&
            (l->applied[m] != intensity || (intensity != 0 && (jo_point_light_color_changed(l, l->applied_color[m]) ||
                                                               jo_point_light_far_change(l, m, intensity) >= JO_POINT_LIGHT_FAR_CHANGE))))
        {
            changed = true;
            if (l->applied[m] == 0)
                *late = false;
        }
    return (changed);
}

void                                jo_3d_point_lights_set_update_work(const int polygons)
{
    __jo_point_light_update_work = JO_MAX(polygons, 1);
}

/** @brief Check if a polygon was drawn with a grid in the last updates: its colors are computed by the update, not when a
 *  polygon is drawn with it (see jo_point_light_detail_grid(): never during an update, when the slave CPU draws) */
static  __jo_force_inline bool      jo_point_light_detail_drawn(const jo_point_light_shade_grid * const grid)
{
    return ((unsigned short)((unsigned short)__jo_point_light_update_count - JO_SHARED(grid->drawn)) <= JO_POINT_LIGHT_DETAIL_DRAWN_UPDATES);
}

/** @brief The colors of the grid of a polygon lit in detail computed again, with the parts it needs when it had them */
static void                         jo_point_light_refresh_detail(const jo_point_light_polygon * const p)
{
    jo_point_light_shade_grid       *grid;
    jo_color                        *colors;
    int                             needed;
    bool                            parts;

    grid = &__jo_point_light_shade_grids[p->detail];
    colors = (jo_color *)JO_CACHE_THROUGH(grid->colors);
    parts = colors[JO_3D_LIGHT_DETAIL_PARTS] != 0;
    jo_point_light_write_detail(p);
    if (!parts)
        return;
    needed = jo_point_light_detail_parts(grid->sums);
    if (needed < JO_SHARED(grid->kept_parts))
        needed = JO_SHARED(grid->kept_parts);
    else
        JO_SHARED(grid->kept_parts) = (unsigned char)needed;
    colors[JO_3D_LIGHT_DETAIL_PARTS] = (jo_color)needed;
}

/** @brief Write the colors of the polygons of the last update (see jo_point_light_write_job()): the polygons of a mesh follow
 *  each other in the list, its tables are marked once */
static void                         jo_point_light_write_polygons(void)
{
    const jo_point_light_polygon    *p;
    jo_color                        *tables = JO_NULL;
    int                             table_first = 0;
    int                             mesh = -1;
    int                             first = 0;
    int                             last = -1;
    int                             index;
    int                             k;

    for (k = 0; k < __jo_point_light_job_count; ++k)
    {
        p = &__jo_point_light_polygons[__jo_point_light_job_polygons[k]];
        // (lit in detail: its colors are written by the update, the colors of its grid here)
        if (p->detail != JO_POINT_LIGHT_NO_DETAIL)
        {
            jo_point_light_refresh_detail(p);
            continue;
        }
        index = p->table;
        if (p->mesh != mesh)
        {
            if (mesh >= 0)
                jo_point_light_mark_tables(mesh, first - table_first, last - table_first);
            mesh = p->mesh;
            table_first = __jo_point_light_mesh_table_first[mesh];
            tables = __jo_point_light_mesh_tables[mesh];
            first = index;
            last = index;
        }
        jo_point_light_write_corners(p, &tables[(index - table_first) * 4]);
        if (index < first)
            first = index;
        if (index > last)
            last = index;
    }
    if (mesh >= 0)
        jo_point_light_mark_tables(mesh, first - table_first, last - table_first);
}

/** @brief Light by pixel (see jo_3d_point_lights_set_per_pixel()): the file made by jo_pixel_light.py, read as it is */
#define JO_PIXEL_LIGHT_MAGIC                "JPX1"
#define JO_PIXEL_LIGHT_MAGIC_SIZE           (4)
#define JO_PIXEL_LIGHT_LEVELS               (32)
#define JO_PIXEL_LIGHT_LEVEL_MASK           (JO_PIXEL_LIGHT_LEVELS - 1)
#define JO_PIXEL_LIGHT_COLORS               (JO_PIXEL_LIGHT_LEVELS * JO_PIXEL_LIGHT_LEVELS)
#define JO_PIXEL_LIGHT_TEXTURE_COLORS       (16)
#define JO_PIXEL_LIGHT_NAME_SIZE            (16)
/** @brief The colors of the pixels are the last 4 palettes of the color RAM */
#define JO_PIXEL_LIGHT_PALETTE_COLORS       (JO_PALETTE_MAX_COLORS + 1)
#define JO_PIXEL_LIGHT_FIRST_PALETTE        (JO_PALETTE_MAX - JO_PIXEL_LIGHT_COLORS / JO_PIXEL_LIGHT_PALETTE_COLORS)
/** @brief The gouraud that adds nothing to a channel */
#define JO_PIXEL_LIGHT_NEUTRAL              (16)

/** @brief A texture of the file: its colors as codes of pixels (its mean color too: the polygons seen on their edge) */
typedef struct
{
    char                            name[JO_PIXEL_LIGHT_NAME_SIZE];
    unsigned short                  codes[JO_PIXEL_LIGHT_TEXTURE_COLORS];
    unsigned short                  mean;
    unsigned short                  reserved;
}                                   jo_pixel_light_texture;

/** @brief The file: the gouraud level of each light (a logarithm), the color of each code, the textures */
typedef struct
{
    char                            magic[JO_PIXEL_LIGHT_MAGIC_SIZE];
    unsigned short                  texture_count;
    unsigned short                  reserved;
    unsigned short                  levels[JO_PIXEL_LIGHT_LEVELS];
    jo_color                        colors[JO_PIXEL_LIGHT_COLORS];
    jo_pixel_light_texture          textures[];
}                                   jo_pixel_light_file;

/** @brief The colors of a texture of the game, given back when the light by pixel is off */
typedef struct
{
    int                             sprite;
    jo_color                        colors[JO_PIXEL_LIGHT_TEXTURE_COLORS];
    unsigned short                  mean;
}                                   jo_pixel_light_saved_texture;

extern unsigned short               __jo_sprite_mean_color[];

static const jo_pixel_light_file    *__jo_pixel_light = JO_NULL;
static jo_pixel_light_saved_texture *__jo_pixel_light_saved = JO_NULL;
static bool                         __jo_pixel_light_on = false;

/** @brief The gouraud color that multiplies a pixel by a light: the levels of its red and of its blue, each one on its
 *  field of the code of the pixel (bits 0 to 4 and 5 to 9) */
static  __jo_force_inline unsigned int  jo_pixel_light_convert(const unsigned short * const levels, const unsigned int color)
{
    return (JO_COLOR_SATURN_RGB(levels[color & JO_PIXEL_LIGHT_LEVEL_MASK], levels[(color >> 10) & JO_PIXEL_LIGHT_LEVEL_MASK],
                                JO_PIXEL_LIGHT_NEUTRAL));
}

/** @brief Copy tables of the work RAM into the VRAM, converted for the light by pixel when it is on */
static void                         jo_point_light_copy_tables(const jo_color * const colors, const int table, const int count)
{
    const volatile unsigned int     *from = (const volatile unsigned int *)JO_CACHE_THROUGH(colors);
    volatile unsigned int           *to = (volatile unsigned int *)(JO_VDP1_VRAM + JO_MULT_BY_8(table));
    const unsigned short            *levels;
    unsigned int                    pair;
    int                             k;

    if (!__jo_pixel_light_on)
    {
        jo_dma_copy_async(colors, (void *)to, (unsigned int)(count * 4 * (int)sizeof(jo_color)));
        return;
    }
    levels = __jo_pixel_light->levels;
    for (k = JO_MULT_BY_2(count); k > 0; --k)
    {
        pair = *from++;
        *to++ = JO_MULT_BY_65536(jo_pixel_light_convert(levels, JO_DIV_BY_65536(pair))) | jo_pixel_light_convert(levels, pair);
    }
}

/** @brief The colors of the polygons whose lights changed written in the tables in the work RAM, then the tables changed
 *  copied into the VRAM by the DMA controller (the CPU goes on), into the copy that the frame drawn by the VDP1 doesn't
 *  read (see __jo_point_light_mesh_table_second): with the changes of the last update too. A job of the slave CPU for an update
 *  started with jo_3d_point_lights_start_update() (after its drawings: the master CPU goes on with the frame; before the
 *  job that sends the frame, which waits for the copies), done by the master CPU when the slave CPU doesn't run
 *  @param argument Not JO_NULL: a job (it waits for its copies)
 */
static void                         jo_point_light_write_job(void *argument)
{
    int                             m;
    int                             first;
    int                             last;
    unsigned short                  table;
    bool                            ready = false;

    jo_point_light_write_polygons();
    for (m = 0; m < __jo_point_light_mesh_count; ++m)
    {
        first = JO_SHARED(__jo_point_light_mesh_dirty_first[m]);
        last = JO_SHARED(__jo_point_light_mesh_dirty_last[m]);
        table = __jo_point_light_mesh_table_first[m];
        if (__jo_point_light_mesh_table_second[m] != 0)
        {
            first = JO_MIN(first, JO_SHARED(__jo_point_light_mesh_last_first[m]));
            last = JO_MAX(last, JO_SHARED(__jo_point_light_mesh_last_last[m]));
            JO_SHARED(__jo_point_light_mesh_last_first[m]) = JO_SHARED(__jo_point_light_mesh_dirty_first[m]);
            JO_SHARED(__jo_point_light_mesh_last_last[m]) = JO_SHARED(__jo_point_light_mesh_dirty_last[m]);
            if (__jo_point_light_job_copy)
                table = __jo_point_light_mesh_table_second[m];
        }
        JO_SHARED(__jo_point_light_mesh_dirty_first[m]) = 0x7fffffff;
        JO_SHARED(__jo_point_light_mesh_dirty_last[m]) = -1;
        if (last < first)
            continue;
        if (!ready)
        {
            __jo_vdp1_wait_previous_table(__jo_point_light_job_frame);
            ready = true;
        }
        jo_point_light_copy_tables(&__jo_point_light_mesh_tables[m][first * 4], table + first, last - first + 1);
    }
    // (as a job: its copies done when it ends, jo_point_light_wait_job() is the wait for the colors in the VRAM)
    if (argument != JO_NULL)
    {
        jo_dma_wait();
        JO_SHARED(__jo_point_light_job_running) = 0;
    }
}

void                                jo_3d_point_lights_start_update(void)
{
    if (__jo_point_light_update_started)
        return;
    __jo_point_light_update_started = true;
    __jo_point_light_frame_copy ^= 1;
    JO_SHARED(__jo_point_light_updating) = 1;
}

void                                jo_3d_point_lights_update(void)
{
    jo_point_light                  *l;
    int                             i;
    int                             k;
    int                             m;
    int                             work;
    int                             cost;
    int                             next;
    bool                            stale;
    bool                            late;
    jo_point_light_polygon          *p;
    unsigned short                  *list;

    ++__jo_point_light_update_count;
    // (the colors of the last update are written and their copies are done: the polygons and the tables can change)
    jo_point_light_wait_job();
    jo_dma_wait();
    // The lights moved: their old light removed, their light computed. The lights whose intensity changed: the difference
    // added on the meshes seen. A light that moves at each frame: its light in detail coarse (5 points of the grids
    // instead of 21), computed in full when it stops. The work of an update is bounded: the lights left keep their light
    // of the last update and come first at the next one (a light that moves or flickers changes at each frame when it is
    // alone, every 2 or 3 frames with others: the frame rate holds). A light added, a mesh added or seen again: never
    // left (it would be seen)
    work = 0;
    next = -1;
    for (i = 0; i < JO_MAX_POINT_LIGHTS; ++i)
    {
        k = __jo_point_light_update_first + i;
        if (k >= JO_MAX_POINT_LIGHTS)
            k -= JO_MAX_POINT_LIGHTS;
        l = &__jo_point_lights[k];
        if (!l->used || l->dynamic)
            continue;
        stale = !l->computed || l->coarse;
        late = !l->urgent;
        // (computed ahead before a mesh came or went: its entries are those of other meshes)
        if (l->urgent)
            l->prepared = false;
        if (!stale)
            l->moving = false;
        // (a light that moved: computed by jo_3d_point_lights_prepare() when the game calls it, put here at the next frame)
        else if (__jo_point_light_prepares && !l->urgent)
            stale = false;
        if (!stale && !jo_point_light_changed_on_meshes(l, &late) && !l->prepared)
            continue;
        // (its work: the one of its last computation; the first light left of the last update is always done)
        cost = stale ? l->entry_count * JO_POINT_LIGHT_COMPUTE_WORK :
               (l->prepared ? l->entry_count + l->ahead.entry_count : l->entry_count);
        if (late && work != 0 && work + cost > __jo_point_light_update_work)
        {
            if (next < 0)
                next = k;
            continue;
        }
        work += JO_MAX(cost, 1);
        if (stale || l->prepared)
            jo_point_light_remove(l);
        if (stale)
        {
            l->coarse = !l->computed && l->moving;
            l->moving = !l->computed;
            jo_point_light_compute(l, false);
        }
        else if (l->prepared)
            jo_point_light_put_ahead(l);
        if (l->entries != JO_NULL)
            for (m = 0; m < __jo_point_light_mesh_count; ++m)
                if (__jo_point_light_mesh_seen[m])
                    jo_point_light_apply(l, m, jo_point_light_intensity(l));
    }
    __jo_point_light_update_first = JO_MAX(next, 0);
    jo_point_light_dynamic_update();
    // The colors of the polygons whose lights changed: written by the slave CPU after its drawings (see
    // jo_point_light_write_job()). The polygons lit in detail: here (the 3D reads their grid and their attribute)
    for (k = 0, m = 0; k < __jo_point_light_dirty_count; ++k)
    {
        p = &__jo_point_light_polygons[__jo_point_light_dirty[k]];
        p->dirty = false;
        if (p->detail != JO_POINT_LIGHT_NO_DETAIL)
        {
            jo_point_light_write_polygon(p);
            // (a grid on the screen: its colors computed with the colors of the other polygons, else when it is drawn)
            if (!jo_point_light_detail_drawn(&__jo_point_light_shade_grids[p->detail]))
                continue;
            JO_SHARED(__jo_point_light_shade_grids[p->detail].dirty) = 0;
        }
        __jo_point_light_dirty[m++] = __jo_point_light_dirty[k];
    }
    // (the grids drawn during the last updates whose colors were not computed: now)
    if (JO_SHARED(__jo_point_light_detail_missed))
    {
        JO_SHARED(__jo_point_light_detail_missed) = 0;
        for (k = 0; k < __jo_point_light_shade_grid_count; ++k)
            if (JO_SHARED(__jo_point_light_shade_grids[k].dirty) && jo_point_light_detail_drawn(&__jo_point_light_shade_grids[k]))
            {
                JO_SHARED(__jo_point_light_shade_grids[k].dirty) = 0;
                __jo_point_light_dirty[m++] = __jo_point_light_shade_grids[k].polygon;
            }
    }
    list = __jo_point_light_dirty;
    __jo_point_light_dirty = __jo_point_light_job_polygons;
    __jo_point_light_dirty_count = 0;
    __jo_point_light_job_polygons = list;
    __jo_point_light_job_count = m;
    late = __jo_point_light_update_started;
    if (late)
        __jo_point_light_update_started = false;
    else
        __jo_point_light_frame_copy ^= 1;
    __jo_point_light_job_copy = __jo_point_light_frame_copy;
    __jo_point_light_job_frame = __jo_vdp1_frame_tag();
    // (an update started with jo_3d_point_lights_start_update(): the game draws with the slave CPU meanwhile, the colors
    // written by it after its drawings. Else written here, as the colors of an update always were)
#ifdef JO_COMPILE_WITH_DUAL_CPU_SUPPORT
    if (late)
    {
        JO_SHARED(__jo_point_light_job_running) = 1;
        __jo_core_add_slave_job(jo_point_light_write_job, &__jo_point_light_job_running);
    }
    else
#endif
        jo_point_light_write_job(JO_NULL);
    JO_SHARED(__jo_point_light_updating) = 0;
#ifdef JO_PC
    __jo_pc_point_lights_start();
    for (JO_ZERO(i), l = __jo_point_lights; i < JO_MAX_POINT_LIGHTS; ++i, ++l)
        if (l->used && l->enabled)
            __jo_pc_point_light(&l->position.x, l->radius * (l->dynamic ? 2 : 4),
                                l->spot || (l->dynamic ? l->dynamic_shadows : l->shadows && __jo_point_light_hit != JO_NULL) ? 0 :
                                jo_point_light_intensity(l) * JO_MAX(l->r, JO_MAX(l->g, l->b)));
#endif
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

void                                jo_3d_point_lights_set_per_pixel(const bool enabled)
{
    const jo_pixel_light_texture    *texture;
    jo_pixel_light_saved_texture    *saved;
    jo_color                        *lut;
    int                             k;
    int                             i;

    if (__jo_pixel_light == JO_NULL || __jo_pixel_light_on == enabled)
        return;
    jo_point_light_wait_job();
    __jo_pixel_light_on = enabled;
    for (JO_ZERO(k); k < (int)__jo_pixel_light->texture_count; ++k)
    {
        texture = &__jo_pixel_light->textures[k];
        saved = &__jo_pixel_light_saved[k];
        if (saved->sprite < 0)
            continue;
        lut = jo_sprite_get_lut(saved->sprite);
        for (i = 1; i < JO_PIXEL_LIGHT_TEXTURE_COLORS; ++i)
            lut[i] = enabled ? texture->codes[i] : saved->colors[i];
        if (saved->mean != 0)
            __jo_sprite_mean_color[saved->sprite] = enabled ? texture->mean : saved->mean;
    }
    // (all the tables written again, in their 2 copies: at the next 2 updates)
    for (JO_ZERO(k); k < __jo_point_light_mesh_count; ++k)
    {
        if (__jo_point_light_mesh_table_count[k] == 0)
            continue;
        jo_point_light_mark_tables(k, 0, __jo_point_light_mesh_table_count[k] - 1);
        JO_SHARED(__jo_point_light_mesh_last_first[k]) = 0;
        JO_SHARED(__jo_point_light_mesh_last_last[k]) = __jo_point_light_mesh_table_count[k] - 1;
    }
}

/** @brief The light by pixel off, its file and its palettes freed, the tables of the meshes with their usual colors */
static void                         jo_pixel_light_free(void)
{
    int                             k;

    if (__jo_pixel_light == JO_NULL)
        return;
    if (__jo_pixel_light_on)
    {
        jo_3d_point_lights_set_per_pixel(false);
        for (JO_ZERO(k); k < __jo_point_light_mesh_count; ++k)
            if (__jo_point_light_mesh_table_count[k] != 0)
                jo_point_light_copy_tables(__jo_point_light_mesh_tables[k], __jo_point_light_mesh_table_first[k],
                                           __jo_point_light_mesh_table_count[k]);
        jo_dma_wait();
    }
    jo_palette_free_from(JO_PIXEL_LIGHT_FIRST_PALETTE);
    jo_free(__jo_pixel_light_saved);
    jo_free((void *)__jo_pixel_light);
    __jo_pixel_light_saved = JO_NULL;
    __jo_pixel_light = JO_NULL;
}

#ifdef JO_COMPILE_WITH_FS_SUPPORT

/** @brief The last 4 palettes of the color RAM with the colors of the pixels (the palettes before them not created yet are
 *  created empty: the color RAM is given in order) */
static bool                         jo_pixel_light_create_palettes(const jo_color * const colors)
{
    jo_palette                      palette;

    if (__jo_vdp2_palette_count < JO_PALETTE_MAX || __jo_current_palette_id >= JO_PIXEL_LIGHT_FIRST_PALETTE)
    {
#ifdef JO_DEBUG
        jo_core_error("The light by pixel needs the palettes %d to %d", JO_PIXEL_LIGHT_FIRST_PALETTE, JO_PALETTE_MAX - 1);
#endif
        return (false);
    }
    do
    {
        jo_create_palette(&palette);
        if (palette.id >= JO_PIXEL_LIGHT_FIRST_PALETTE)
            jo_palette_set_colors(&palette, 1, &colors[(palette.id - JO_PIXEL_LIGHT_FIRST_PALETTE) * JO_PIXEL_LIGHT_PALETTE_COLORS + 1],
                                  JO_PALETTE_MAX_COLORS);
    } while (palette.id < JO_PALETTE_MAX - 1);
    return (true);
}

/** @brief Find a texture of the file among the ones of the models, keep its colors */
static void                         jo_pixel_light_save_texture(const jo_pixel_light_texture * const texture,
                                                                jo_pixel_light_saved_texture * const saved)
{
    const jo_color                  *lut;
    int                             i;

    saved->sprite = jo_3d_model_loaded_texture(texture->name);
    lut = saved->sprite < 0 ? JO_NULL : jo_sprite_get_lut(saved->sprite);
    if (lut == JO_NULL)
    {
#ifdef JO_DEBUG
        jo_core_error("%s: no texture of 16 colors with this name", texture->name);
#endif
        saved->sprite = -1;
        return;
    }
    for (JO_ZERO(i); i < JO_PIXEL_LIGHT_TEXTURE_COLORS; ++i)
        saved->colors[i] = lut[i];
    saved->mean = __jo_sprite_mean_color[saved->sprite];
}

bool                                jo_3d_point_lights_load_per_pixel(const char * const filename)
{
    jo_pixel_light_file             *file;
    int                             len;
    int                             k;

    jo_pixel_light_free();
    file = (jo_pixel_light_file *)jo_fs_read_file(filename, &len);
    if (file == JO_NULL)
        return (false);
    if (len < (int)sizeof(*file) || jo_memcmp(file->magic, JO_PIXEL_LIGHT_MAGIC, JO_PIXEL_LIGHT_MAGIC_SIZE) != 0 ||
        len < (int)(sizeof(*file) + file->texture_count * sizeof(file->textures[0])))
    {
#ifdef JO_DEBUG
        jo_core_error("%s: not a file of jo_pixel_light.py", filename);
#endif
        jo_free(file);
        return (false);
    }
    __jo_pixel_light_saved = (jo_pixel_light_saved_texture *)jo_malloc((int)file->texture_count * (int)sizeof(*__jo_pixel_light_saved));
    if (__jo_pixel_light_saved == JO_NULL || !jo_pixel_light_create_palettes(file->colors))
    {
        if (__jo_pixel_light_saved != JO_NULL)
            jo_free(__jo_pixel_light_saved);
        __jo_pixel_light_saved = JO_NULL;
        jo_free(file);
        return (false);
    }
    for (JO_ZERO(k); k < (int)file->texture_count; ++k)
        jo_pixel_light_save_texture(&file->textures[k], &__jo_pixel_light_saved[k]);
    __jo_pixel_light = file;
    return (true);
}

#endif /* !JO_COMPILE_WITH_FS_SUPPORT */

void                                jo_3d_point_lights_clear(void)
{
    volatile jo_color               *table;
    jo_point_light_polygon          *p;
    int                             k;
    int                             j;

    // (the copy of jo_3d_point_lights_update() ended first: it would write the lit tables again after them)
    jo_point_light_wait_job();
    jo_dma_wait();
    jo_pixel_light_free();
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
        if (__jo_point_lights[k].details != JO_NULL)
            jo_free(__jo_point_lights[k].details);
        __jo_point_lights[k].details = JO_NULL;
        __jo_point_lights[k].detail_capacity = 0;
        if (__jo_point_lights[k].ahead.entries != JO_NULL)
            jo_free(__jo_point_lights[k].ahead.entries);
        if (__jo_point_lights[k].ahead.details != JO_NULL)
            jo_free(__jo_point_lights[k].ahead.details);
        if (__jo_point_lights[k].dynamic_polygons != JO_NULL)
            jo_free(__jo_point_lights[k].dynamic_polygons);
        if (__jo_point_lights[k].dynamic_values != JO_NULL)
            jo_free(__jo_point_lights[k].dynamic_values);
        __jo_point_lights[k].dynamic_polygons = JO_NULL;
        __jo_point_lights[k].dynamic_values = JO_NULL;
        __jo_point_lights[k].dynamic_capacity = 0;
        __jo_point_lights[k].dynamic_count = 0;
        __jo_point_lights[k].dynamic_signature = 0;
        jo_memset(&__jo_point_lights[k].ahead, 0, sizeof(__jo_point_lights[k].ahead));
        __jo_point_lights[k].prepared = false;
        __jo_point_lights[k].used = false;
    }
    jo_point_light_changed();
    // (the textures are freed with the meshes: others can come at the same addresses)
    jo_memset(__jo_point_light_texture_address, 0, sizeof(__jo_point_light_texture_address));
    jo_point_light_wait_job();
    jo_dma_wait();
    for (k = 0; k < __jo_point_light_mesh_count; ++k)
    {
        for (j = 0; j < (int)__jo_point_light_meshes[k]->data.polygon_count; ++j)
            if (__jo_point_light_detail_of[k][j] != JO_POINT_LIGHT_NO_DETAIL)
                ((jo_3d_mesh *)__jo_point_light_meshes[k])->data.attributes[j].sort &= (unsigned char)~JO_3D_LIGHT_IN_DETAIL;
        jo_free(__jo_point_light_polygon_of[k]);
        jo_free(__jo_point_light_detail_of[k]);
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
    __jo_point_light_update_started = false;
    JO_SHARED(__jo_point_light_updating) = 0;
    __jo_3d_gouraud_frame_offset = JO_NULL;
    __jo_3d_light_details = JO_NULL;
    __jo_3d_light_detail_grid = JO_NULL;
    __jo_point_light_mesh_count = 0;
    ++__jo_3d_light_detail_generation;
    if (__jo_point_light_shade_grids != JO_NULL)
        jo_free(__jo_point_light_shade_grids);
    __jo_point_light_shade_grids = JO_NULL;
    __jo_point_light_shade_grid_count = 0;
    __jo_point_light_shade_grid_capacity = 0;
    if (__jo_point_light_polygons != JO_NULL)
        jo_free(__jo_point_light_polygons);
    if (__jo_point_light_dirty != JO_NULL)
        jo_free(__jo_point_light_dirty);
    if (__jo_point_light_dynamic != JO_NULL)
        jo_free(__jo_point_light_dynamic);
    if (__jo_point_light_job_polygons != JO_NULL)
        jo_free(__jo_point_light_job_polygons);
    __jo_point_light_job_polygons = JO_NULL;
    __jo_point_light_job_count = 0;
    __jo_point_light_dynamic = JO_NULL;
    __jo_point_light_dynamic_count = 0;
    __jo_point_light_dynamic_stale = true;
    __jo_point_light_polygons = JO_NULL;
    __jo_point_light_dirty = JO_NULL;
    __jo_point_light_dirty_count = 0;
    __jo_point_light_polygon_count = 0;
    __jo_point_light_polygon_capacity = 0;
    __jo_point_light_hit = JO_NULL;
    jo_3d_point_lights_set_shadow_boxes(JO_NULL, 0);
}

#endif /* !JO_COMPILE_WITH_3D_SUPPORT */

/*
** END OF FILE
*/
