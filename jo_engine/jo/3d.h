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
/** @file 3d.h
 *  @author Johannes Fetz
 *
 *  @brief Jo Engine 3D basics
 *  @bug No known bugs.
 */

#ifndef __JO_3D_H__
# define __JO_3D_H__

#ifdef __cplusplus
extern "C" {
#endif

#ifdef JO_COMPILE_WITH_3D_SUPPORT

/** @brief Plane vertice table */
# define JO_3D_PLANE_VERTICES(SIZE) \
{ \
  { -SIZE, -SIZE, 0 }, \
  { SIZE, -SIZE, 0 }, \
  { SIZE, SIZE, 0 }, \
  { -SIZE, SIZE, 0 } \
}

/** @brief Triangle vertice table */
# define JO_3D_TRIANGLE_VERTICES(SIZE) \
{ \
  { -SIZE, -SIZE, 0 }, \
  { SIZE, -SIZE, 0 }, \
  { SIZE, SIZE, 0 } \
}

/** @brief Cube vertice table (its faces turned toward the inside, a room: jo_3d_turn_quads_inside_out() for a box seen
 *  from the outside) */
# define JO_3D_CUBE_VERTICES(SIZE) \
{ \
  { -SIZE, -SIZE, SIZE }, \
  { SIZE, -SIZE, SIZE }, \
  { SIZE, SIZE, SIZE }, \
  { -SIZE, SIZE, SIZE }, \
  { -SIZE, -SIZE, -SIZE }, \
  { -SIZE, -SIZE, SIZE }, \
  { -SIZE, SIZE, SIZE }, \
  { -SIZE, SIZE, -SIZE }, \
  { SIZE, -SIZE, -SIZE }, \
  { -SIZE, -SIZE, -SIZE }, \
  { -SIZE, SIZE, -SIZE }, \
  { SIZE, SIZE, -SIZE }, \
  { SIZE, -SIZE, SIZE }, \
  { SIZE, -SIZE, -SIZE }, \
  { SIZE, SIZE, -SIZE }, \
  { SIZE, SIZE, SIZE }, \
  { -SIZE, -SIZE, -SIZE }, \
  { SIZE, -SIZE, -SIZE }, \
  { SIZE, -SIZE, SIZE }, \
  { -SIZE, -SIZE, SIZE }, \
  { -SIZE, SIZE, SIZE }, \
  { SIZE, SIZE, SIZE }, \
  { SIZE, SIZE, -SIZE }, \
  { -SIZE, SIZE, -SIZE } \
}

/** @brief Vertice structure */
typedef jo_pos3D    jo_vertice;

/** @brief Vertex count of a quad (jo_3d_create_mesh_from_vertices() takes 4 vertices for each quad) */
# define JO_3D_QUAD_VERTEX_COUNT    (4)

/** @brief Fill the 4 vertices of a quad (a parallelogram) from its center and 2 half edges, in the order of
 *  JO_3D_PLANE_VERTICES(): center - right - down, center + right - down, center + right + down, center - right + down
 *  @param vertices The 4 vertices to fill (for instance a part of the table given to jo_3d_create_mesh_from_vertices())
 *  @param center Center of the quad
 *  @param right Half of the edge from the first vertex to the second one (the top edge of the texture, left to right)
 *  @param down Half of the edge from the first vertex to the fourth one (the left edge of the texture, top to bottom)
 *  @remarks The front face is the side opposite to the cross product right x down: seen from there, the vertices turn
 *  clockwise (Y down). For instance right = (S, 0, 0) and down = (0, S, 0) give JO_3D_PLANE_VERTICES(S), facing -Z;
 *  right = (S, 0, 0) and down = (0, 0, -S) give a floor tile facing up (-Y) with the top of its texture toward +Z
 */
static  __jo_force_inline void      jo_3d_set_quad_vertices(jo_vertice * const vertices, const jo_vertice * const center,
                                                            const jo_vertice * const right, const jo_vertice * const down)
{
    vertices[0].x = center->x - right->x - down->x;
    vertices[0].y = center->y - right->y - down->y;
    vertices[0].z = center->z - right->z - down->z;
    vertices[1].x = center->x + right->x - down->x;
    vertices[1].y = center->y + right->y - down->y;
    vertices[1].z = center->z + right->z - down->z;
    vertices[2].x = center->x + right->x + down->x;
    vertices[2].y = center->y + right->y + down->y;
    vertices[2].z = center->z + right->z + down->z;
    vertices[3].x = center->x - right->x + down->x;
    vertices[3].y = center->y - right->y + down->y;
    vertices[3].z = center->z - right->z + down->z;
}

/** @brief Turn quads to the other side (each quad: its vertices 0 and 1 swapped, and 2 and 3): the front face of each
 *  one becomes its back face, its texture mirrored left to right (read in the same direction from the other side)
 *  @param vertices The vertices of the quads (4 per quad, the table given to jo_3d_create_mesh_from_vertices())
 *  @param quad_count Quad count
 *  @remarks Before the mesh is created (it computes the normals of the polygons from the vertices)
 */
void                                jo_3d_turn_quads_inside_out(jo_vertice * const vertices, const unsigned int quad_count);

/** @brief Default perspective angle in degree (see jo_3d_perspective_angle()) */
# define JO_3D_DEFAULT_PERSPECTIVE_ANGLE    (90)

/** @brief Default display level (see jo_3d_display_level()) */
# define JO_3D_DEFAULT_DISPLAY_LEVEL        (4)

/*
** 3D model data
*/

/** @brief Polygon sort: same depth as the previous polygon */
# define JO_3D_SORT_PREVIOUS                (0)
/** @brief Polygon sort: depth of the nearest vertex */
# define JO_3D_SORT_MIN                     (1)
/** @brief Polygon sort: depth of the farthest vertex */
# define JO_3D_SORT_MAX                     (2)
/** @brief Polygon sort: average depth of the 4 vertices */
# define JO_3D_SORT_CENTER                  (3)
/** @brief Polygon sort mask */
# define JO_3D_SORT_MASK                    (3)

/** @brief Polygon hidden when seen from the back */
# define JO_3D_SINGLE_PLANE                 (0)
/** @brief Polygon always displayed */
# define JO_3D_DUAL_PLANE                   (1)

/** @brief Polygon option: no option */
# define JO_3D_NO_OPTION                    (0)
/** @brief Polygon option: textured polygon */
# define JO_3D_USE_TEXTURE                  (JO_VDP1_OPTION_USE_TEXTURE)
/** @brief Polygon option: lighting (see jo_3d_light()) */
# define JO_3D_USE_LIGHT                    (1 << 3)
/** @brief Polygon option: the color is a palette (no lighting) */
# define JO_3D_USE_PALETTE                  (1 << 5)
/** @brief No texture */
# define JO_3D_NO_TEXTURE                   (0)

/** @brief A member of a model, that has its name of the SGL too with JO_COMPILE_WITH_SGL_MODULE = 1 (the same memory): a game written
 *  with a version of the engine that was on the SGL uses both, mesh->data.attbl[0].atrb is mesh->data.attributes[0].draw_mode */
# ifdef JO_COMPILE_WITH_SGL_SUPPORT
#  define JO_3D_SGL_MEMBER(MEMBER, SGL_MEMBER)  union { MEMBER; SGL_MEMBER; }
# else
#  define JO_3D_SGL_MEMBER(MEMBER, SGL_MEMBER)  MEMBER
# endif

/** @brief Polygon (quadrilateral, a triangle repeats the last vertex) */
typedef struct
{
    JO_3D_SGL_MEMBER(jo_pos3D_fixed normal, jo_fixed norm[3]);              // Normal vector (unit vector) used for lighting (see jo_3d_mesh_normals_changed())
    JO_3D_SGL_MEMBER(unsigned short vertices[4], unsigned short Vertices[4]);   // Vertex indexes
}                       jo_3d_polygon;

/** @brief Polygon attribute */
typedef struct
{
    JO_3D_SGL_MEMBER(unsigned char plane, unsigned char flag);              // JO_3D_SINGLE_PLANE or JO_3D_DUAL_PLANE
    unsigned char       sort;                                               // JO_3D_SORT_xxx | JO_3D_USE_xxx options
    JO_3D_SGL_MEMBER(unsigned short texture_id, unsigned short texno);      // Sprite id
    JO_3D_SGL_MEMBER(unsigned short draw_mode, unsigned short atrb);        // JO_VDP1_COLOR_MODE_xxx | JO_VDP1_COLOR_CALC_xxx | ...
    JO_3D_SGL_MEMBER(unsigned short color, unsigned short colno);           // RGB color or palette
    JO_3D_SGL_MEMBER(unsigned short gouraud_table, unsigned short gstb);    // Gouraud table address / 8
    JO_3D_SGL_MEMBER(unsigned short direction, unsigned short dir);         // JO_VDP1_FUNCTION_xxx | flip
}                       jo_3d_polygon_attribute;

/** @brief Polygon data (3D model) */
typedef struct
{
    JO_3D_SGL_MEMBER(jo_pos3D_fixed *points, jo_fixed (*pntbl)[3]);
    JO_3D_SGL_MEMBER(unsigned int point_count, unsigned int nbPoint);
    JO_3D_SGL_MEMBER(jo_3d_polygon *polygons, jo_3d_polygon *pltbl);
    JO_3D_SGL_MEMBER(unsigned int polygon_count, unsigned int nbPolygon);
    JO_3D_SGL_MEMBER(jo_3d_polygon_attribute *attributes, jo_3d_polygon_attribute *attbl);
}                               jo_3d_polygon_data;

/** @brief Range of polygons of a mesh (see jo_3d_mesh_draw_ranges()) */
typedef struct
{
    unsigned short              first;          // Index of the first polygon
    unsigned short              count;          // Number of polygons
}                               jo_3d_polygon_range;

/** @brief Polygon attribute initializer
 *  @param PLANE JO_3D_SINGLE_PLANE or JO_3D_DUAL_PLANE
 *  @param SORT JO_3D_SORT_xxx
 *  @param TEXTURE Sprite id (JO_3D_NO_TEXTURE)
 *  @param COLOR RGB color or palette
 *  @param GOURAUD Gouraud table address / 8 (JO_VDP1_NO_GOURAUD)
 *  @param DRAW_MODE JO_VDP1_COLOR_MODE_xxx | JO_VDP1_COLOR_CALC_xxx | ...
 *  @param DIRECTION JO_VDP1_SPRITE_NO_FLIP, JO_VDP1_POLYGON, etc
 *  @param OPTIONS JO_3D_USE_xxx (JO_3D_NO_OPTION)
 */
# define JO_3D_ATTRIBUTE(PLANE, SORT, TEXTURE, COLOR, GOURAUD, DRAW_MODE, DIRECTION, OPTIONS) \
    {(PLANE), (SORT) | JO_VDP1_DIRECTION_OPTIONS(DIRECTION) | (OPTIONS), (TEXTURE), (DRAW_MODE) | JO_VDP1_DIRECTION_DRAW_MODE(DIRECTION), \
     (COLOR), (GOURAUD), JO_VDP1_DIRECTION_COMMAND(DIRECTION)}

/** @brief Polygon normal initializer
 *  @param X Normal X (float)
 *  @param Y Normal Y (float)
 *  @param Z Normal Z (float)
 */
# define JO_3D_NORMAL(X, Y, Z)              {JO_FLOAT_TO_FIXED(X), JO_FLOAT_TO_FIXED(Y), JO_FLOAT_TO_FIXED(Z)}

/** @brief Polygon vertices initializer
 *  @param A First vertex index
 *  @param B Second vertex index
 *  @param C Third vertex index
 *  @param D Fourth vertex index (same as C for a triangle)
 */
# define JO_3D_VERTICES(A, B, C, D)         {(A), (B), (C), (D)}

/** @brief Camera structure */
typedef struct
{
    union
    {
        jo_fixed    viewpoint[3];
        jo_pos3D    viewpoint_pos;
    };
    union
    {
        jo_fixed    target[3];
        jo_pos3D    target_pos;
    };
    jo_angle        z_angle;
}                   jo_camera;

/** @brief Quadrilateral shape structure
 *  @remarks Accessed as jo_3d_mesh (may alias)
 */
typedef struct __jo_may_alias
{
    jo_3d_polygon_data       data;
    jo_3d_polygon_attribute        attribute;
}               jo_3d_quad;

/** @brief Mesh structure */
typedef struct
{
    jo_3d_polygon_data       data;
}               jo_3d_mesh;

/** @brief Sprite quads (internal engine usage): a quad per sprite, the table allocated with the first quad (JO_NULL: none)
 *  @warning MC Hammer: don't touch this
 */
extern jo_3d_quad **__jo_sprite_quad;
bool    jo_3d_create_sprite_quad(const int sprite_id);


/*
 ██████╗ █████╗ ███╗   ███╗███████╗██████╗  █████╗
██╔════╝██╔══██╗████╗ ████║██╔════╝██╔══██╗██╔══██╗
██║     ███████║██╔████╔██║█████╗  ██████╔╝███████║
██║     ██╔══██║██║╚██╔╝██║██╔══╝  ██╔══██╗██╔══██║
╚██████╗██║  ██║██║ ╚═╝ ██║███████╗██║  ██║██║  ██║
 ╚═════╝╚═╝  ╚═╝╚═╝     ╚═╝╚══════╝╚═╝  ╚═╝╚═╝  ╚═╝

*/

/*
** Internal usage
*/
/** @brief Polygon count of the current frame (Internal usage) */
extern unsigned short               __jo_3d_polygon_count;
/** @brief Polygon count of the frame before (Internal usage, see jo_3d_get_last_frame_polygon_count()) */
extern unsigned short               __jo_3d_last_frame_polygon_count;
/** @brief Vertice count of the current frame (Internal usage) */
extern unsigned short               __jo_3d_vertice_count;
/** @brief Displayed polygon count of the current frame (Internal usage) */
extern unsigned short               __jo_3d_displayed_polygon_count;
/** @brief Multiply the current matrix by a camera matrix (Internal usage)
 *  @param camera Camera position (x, y, z)
 *  @param target Point looked at by the camera (x, y, z)
 *  @param angle Rotation around the view axis
 *  @remarks Y axis goes down, so the world "up" vector is -Y
 */
void                                __jo_3d_look_at(const jo_fixed * const camera, const jo_fixed * const target, const jo_angle angle);
/** @brief Translate the current matrix (Internal usage)
 *  @param x Horizontal translation
 *  @param y Vertical translation
 *  @param z Depth translation
 */
void                                __jo_3d_translate(const jo_fixed x, const jo_fixed y, const jo_fixed z);
/** @brief Scale the current matrix (Internal usage)
 *  @param x Horizontal scale (JO_FIXED_1 = no scale)
 *  @param y Vertical scale (JO_FIXED_1 = no scale)
 *  @param z Depth scale (JO_FIXED_1 = no scale)
 */
void                                __jo_3d_scale(const jo_fixed x, const jo_fixed y, const jo_fixed z);
/** @brief X axis for __jo_3d_rotate() */
# define JO_3D_AXIS_X                       (0)
/** @brief Y axis for __jo_3d_rotate() */
# define JO_3D_AXIS_Y                       (1)
/** @brief Z axis for __jo_3d_rotate() */
# define JO_3D_AXIS_Z                       (2)
/** @brief Rotate the current matrix around an axis (Internal usage)
 *  @param axis JO_3D_AXIS_X, JO_3D_AXIS_Y or JO_3D_AXIS_Z
 *  @param angle Rotation angle (0x10000 = 360 degrees)
 */
void                                __jo_3d_rotate(const int axis, const jo_angle angle);
/** @brief Set light direction (Internal usage)
 *  @param light Light direction (unit vector) in the current matrix space
 *  @remarks The vector is transformed by the current matrix, so call it after jo_3d_camera_look_at()
 */
void                                __jo_3d_light(const jo_pos3D_fixed * const light);
/** @brief Set perspective angle (Internal usage)
 *  @param angle Horizontal field of view (0x4000 = 90 degrees)
 *  @remarks Changes the projection distance used by 3D polygons, 3D sprites and the rotation scroll screen
 */
void                                __jo_3d_set_perspective(const jo_angle angle);
/** @brief The next 3D polygons (of the master CPU) are a front layer: drawn after (over) all the other polygons, sorted
 *  among themselves with the depth divided by 2^shift (a rear-view mirror: its content is far away, but in front of the
 *  view of the camera; draw a background first)
 *  @param shift The depth is divided by 2^shift (the sort keys of the layer stay small: 1 + z / 2^shift), -1: the normal
 *  sort again
 *  @remarks The sort keys of the other polygons must stay bigger: their depth bias (see jo_3d_set_depth_bias())
 */
void                                jo_3d_set_front_layer(const int shift);

/** @brief Points of a mesh transformed by their own matrix (see __jo_3d_draw_parts()) */
typedef struct
{
    jo_fixed                        (*matrix)[3];   // 4 rows of 3 (the matrix of the camera and of the part)
    unsigned short                  first;          // First point
    unsigned short                  count;          // Number of points
}                                   jo_3d_part;

/** @brief Draw polygons using the current matrix (Internal usage)
 *  @param pdata Polygon data (vertices, polygons and attributes)
 *  @param point_count Number of points transformed (the first ones of pdata)
 *  @param ranges Ranges of polygons drawn (JO_NULL: all the polygons)
 *  @param range_count Number of ranges
 *  @return false if the VDP1 command table is full
 *  @remarks Hidden polygons (behind the camera, outside the window or seen from the back) are skipped
 */
/** @brief Draw some ranges of polygons whose points are known: only the points from first_point to point_count - 1 are
 *  transformed (see jo_3d_mesh_draw_ranges(); the chunks of the cells)
 *  @param first_point First point used by the polygons of the ranges (none before it)
 */
bool                                __jo_3d_draw_ranges_from(const jo_3d_polygon_data * const pdata, const unsigned int first_point,
                                                             const unsigned int point_count,
                                                             const jo_3d_polygon_range * const ranges, const int range_count);

bool                                __jo_3d_draw_ranges(const jo_3d_polygon_data * const pdata, const unsigned int point_count,
                                                        const jo_3d_polygon_range * const ranges, const int range_count);

/** @brief Draw polygons using the current matrix (Internal usage)
 *  @param pdata Polygon data (vertices, polygons and attributes)
 *  @return false if the VDP1 command table is full
 */
static  __jo_force_inline bool      __jo_3d_draw(const jo_3d_polygon_data * const pdata)
{
    return (__jo_3d_draw_ranges(pdata, pdata->point_count, JO_NULL, 0));
}

/** @brief Set the viewpoint of the camera (where the cameraman is)
 *  @param cam Pointer to a camera struct
 *  @param x X coord
 *  @param y Y coord
 *  @param z Z coord
 */
static  __jo_force_inline void      jo_3d_camera_set_viewpoint(jo_camera * const cam, const int x, const int y, const int z)
{
    cam->viewpoint_pos.x = JO_MULT_BY_65536(x);
    cam->viewpoint_pos.y = JO_MULT_BY_65536(y);
    cam->viewpoint_pos.z = JO_MULT_BY_65536(z);
}

/** @brief Set the target of the camera (where the scene is located)
 *  @param cam Pointer to a camera struct
 *  @param x X coord
 *  @param y Y coord
 *  @param z Z coord
 */
static  __jo_force_inline void      jo_3d_camera_set_target(jo_camera * const cam, const int x, const int y, const int z)
{
    cam->target_pos.x = JO_MULT_BY_65536(x);
    cam->target_pos.y = JO_MULT_BY_65536(y);
    cam->target_pos.z = JO_MULT_BY_65536(z);
}

/** @brief Set the angle of the camera
 *  @param cam Pointer to a camera struct
 *  @param angle Z-angle in degree
 */
static  __jo_force_inline void      jo_3d_camera_set_z_angle(jo_camera * const cam, const int angle)
{
    cam->z_angle = jo_DEGtoANG_int(angle);
}

/** @brief Initialize the camera with default values
 *  @param cam Pointer to a camera struct
 */
static  __jo_force_inline void      jo_3d_camera_init(jo_camera * const cam)
{
    jo_3d_camera_set_viewpoint(cam, 0, 0, -150);
    jo_3d_camera_set_target(cam, 0, 0, 0);
    jo_3d_camera_set_z_angle(cam, 0);
}

/** @brief look at the camera
 *  @param cam Pointer to a camera struct
 */
static  __jo_force_inline void      jo_3d_camera_look_at(jo_camera * const cam)
{
    __jo_3d_look_at(cam->viewpoint, cam->target, cam->z_angle);
}

/** @brief The view of a camera placed by its axes, in place of jo_3d_camera_look_at(): a camera that follows an object
 *  upside down (a loop of a track, a plane that rolls), without a vertical of the world nor angles
 *  @param eye Position of the camera (world units, Q16.16)
 *  @param right Its right (unit vector)
 *  @param down Its down: the down of the screen (unit vector, the Saturn Y goes down)
 *  @param forward Where it looks (unit vector)
 *  @remarks The 3 axes at right angles. The vertical screen (jo_tate_set()) is not turned: build the axes turned
 */
void                                jo_3d_look_from_axes(const jo_pos3D_fixed * const eye, const jo_pos3D_fixed * const right,
                                                         const jo_pos3D_fixed * const down, const jo_pos3D_fixed * const forward);

/** @brief The whole of an input of jo_3d_free_camera_move() (a key held, a stick at its end) */
# define JO_3D_FREE_CAMERA_FULL             (256)
/** @brief Speeds of a free camera after jo_3d_free_camera_init(), for each tick of 1/60 s: about 170 and 110 degrees per
 *  second */
# define JO_3D_FREE_CAMERA_TURN_SPEED       JO_DEG_TO_ANGLE(2.8)
# define JO_3D_FREE_CAMERA_LOOK_SPEED       JO_DEG_TO_ANGLE(1.8)
/** @brief How far a free camera looks up and down after jo_3d_free_camera_init() */
# define JO_3D_FREE_CAMERA_PITCH_MAX        JO_DEG_TO_ANGLE(60)

/** @brief A camera moved freely (a walk in a level, a fly over a scene, the camera of a sample): it goes forward and aside
 *  and turns at speeds that ease in and out, as far as the time of the last frame (the same speed at any frame rate, in
 *  PAL and in NTSC)
 *  @remarks jo_3d_free_camera_init() once, then at each frame jo_3d_free_camera_move_with_pad() or
 *  jo_3d_free_camera_move(), the collisions of the game on its position, and jo_3d_free_camera_look_at()
 */
typedef struct
{
    /** @brief The eye (world): the game can change it (a collision, a teleport) */
    jo_pos3D_fixed  position;
    /** @brief Where it looks around the Y axis (0: toward +Z) and up or down (see jo_3d_free_camera_set_angles()) */
    jo_angle        yaw;
    jo_angle        pitch;
    /** @brief Its top speeds for each tick of 1/60 s: world units (Q16.16) forward and aside, angles */
    jo_fixed        walk_speed;
    jo_angle        turn_speed;
    jo_angle        look_speed;
    /** @brief How far it looks up and down */
    jo_angle        pitch_max;
    /** @brief Its speeds now and its angles in fine steps (Internal usage) */
    jo_fixed        forward;
    jo_fixed        aside;
    int             turn;
    int             look;
    unsigned int    yaw_steps;
    int             pitch_steps;
}                   jo_3d_free_camera;

/** @brief Prepare a free camera: at the origin, looking toward +Z, with the default turn speeds
 *  @param cam Free camera
 *  @param walk_speed Its top speed forward and aside for each tick of 1/60 s (world units, Q16.16)
 */
void                                jo_3d_free_camera_init(jo_3d_free_camera * const cam, const jo_fixed walk_speed);

/** @brief Turn a free camera at once (a cut, a camera on a path that the player takes back): its speeds are zeroed
 *  @param cam Free camera
 *  @param yaw Angle around the Y axis
 *  @param pitch Angle up (positive) or down
 */
void                                jo_3d_free_camera_set_angles(jo_3d_free_camera * const cam, const jo_angle yaw, const jo_angle pitch);

/** @brief Move a free camera for the time of the last frame (jo_core_get_frame_ticks()): once per frame
 *  @param cam Free camera
 *  @param forward Forward (JO_3D_FREE_CAMERA_FULL) or backward (-JO_3D_FREE_CAMERA_FULL), less for an analog stick, 0: it
 *  eases to a stop
 *  @param aside To its right (positive) or to its left
 *  @param turn Turn to the right (positive) or to the left
 *  @param look Look up (positive) or down
 *  @return true if an input is not 0
 */
bool                                jo_3d_free_camera_move(jo_3d_free_camera * const cam, const int forward, const int aside, const int turn,
                                                           const int look);

/** @brief jo_3d_free_camera_move() with a pad: Up and Down forward and backward, Left and Right turn, L and R aside, X and
 *  Y look up and down
 *  @param cam Free camera
 *  @param port Port of the pad (JO_INPUT_PORT1_FIRST_DEVICE...)
 *  @return true if one of these keys is pressed
 */
bool                                jo_3d_free_camera_move_with_pad(jo_3d_free_camera * const cam, const int port);

/** @brief Look at the scene from a free camera (jo_3d_camera_look_at() from its position along its angles)
 *  @param cam Free camera
 */
void                                jo_3d_free_camera_look_at(const jo_3d_free_camera * const cam);

/** @brief The whole of an input of jo_3d_orbit_camera_move() (a key held, a stick at its end) */
# define JO_3D_ORBIT_CAMERA_FULL            (256)
/** @brief Turn speed of an orbit camera after jo_3d_orbit_camera_init(), for each tick of 1/60 s: 120 degrees per second */
# define JO_3D_ORBIT_CAMERA_TURN_SPEED      JO_DEG_TO_ANGLE(2)

/** @brief A camera that turns around a target and looks at it (an object shown, a character followed, the camera of a
 *  sample): it turns, comes nearer and goes up at speeds that ease in and out, as far as the time of the last frame (the
 *  same speed at any frame rate, in PAL and in NTSC)
 *  @remarks jo_3d_orbit_camera_init() once, then at each frame jo_3d_orbit_camera_move_with_pad() or
 *  jo_3d_orbit_camera_move(), and jo_3d_orbit_camera_look_at()
 */
typedef struct
{
    /** @brief The point it turns around and looks at (world): the game can change it (it follows a character) */
    jo_pos3D_fixed  target;
    /** @brief Where it looks around the Y axis (0: toward +Z, the camera at -Z of its target): the game can change it (a
     *  camera that turns on its own) */
    jo_angle        yaw;
    /** @brief Its distance to its target on the ground and its height above it (world units, Q16.16): the game can change
     *  them */
    jo_fixed        distance;
    jo_fixed        height;
    /** @brief Its limits (after jo_3d_orbit_camera_init(): from a quarter of its distance to 4 times its distance, as
     *  high and as low as its farthest distance) */
    jo_fixed        distance_min;
    jo_fixed        distance_max;
    jo_fixed        height_min;
    jo_fixed        height_max;
    /** @brief Its top speeds for each tick of 1/60 s: angle, world units (Q16.16) nearer or farther, up or down */
    jo_angle        turn_speed;
    jo_fixed        zoom_speed;
    jo_fixed        rise_speed;
    /** @brief Its speeds now and its angle in fine steps (Internal usage) */
    int             turn;
    jo_fixed        zoom;
    jo_fixed        rise;
    unsigned int    yaw_fraction;
}                   jo_3d_orbit_camera;

/** @brief Prepare an orbit camera: its target at the origin, the camera at -Z of it, looking toward +Z
 *  @param cam Orbit camera
 *  @param distance Its distance to its target on the ground (world units, Q16.16): its speeds nearer, farther, up and down
 *  are distance / 128 for each tick of 1/60 s
 *  @param height Its height above its target (world units, Q16.16)
 */
void                                jo_3d_orbit_camera_init(jo_3d_orbit_camera * const cam, const jo_fixed distance, const jo_fixed height);

/** @brief Move an orbit camera for the time of the last frame (jo_core_get_frame_ticks()): once per frame
 *  @param cam Orbit camera
 *  @param turn Around its target to its right (JO_3D_ORBIT_CAMERA_FULL) or to its left (-JO_3D_ORBIT_CAMERA_FULL), less for
 *  an analog stick, 0: it eases to a stop
 *  @param zoom Nearer (positive) or farther
 *  @param rise Up (positive) or down
 *  @return true if an input is not 0
 */
bool                                jo_3d_orbit_camera_move(jo_3d_orbit_camera * const cam, const int turn, const int zoom, const int rise);

/** @brief jo_3d_orbit_camera_move() with a pad: Left and Right turn, Up and Down nearer and farther, R and L up and down
 *  @param cam Orbit camera
 *  @param port Port of the pad (JO_INPUT_PORT1_FIRST_DEVICE...)
 *  @return true if one of these keys is pressed
 */
bool                                jo_3d_orbit_camera_move_with_pad(jo_3d_orbit_camera * const cam, const int port);

/** @brief Where an orbit camera is
 *  @param cam Orbit camera
 *  @param position Its eye (world, Q16.16)
 */
void                                jo_3d_orbit_camera_get_position(const jo_3d_orbit_camera * const cam, jo_pos3D_fixed * const position);

/** @brief The view axes of an orbit camera, without the matrix of the 3D: for a plane of the VDP2, a software renderer
 *  (jo_vdp2_rotation_set_axes()), a sprite
 *  @param cam Camera
 *  @param right Direction of the right of the screen (length 1, in the world: Y down)
 *  @param down Direction of its bottom
 *  @param forward Direction of the view, from the camera to its target
 */
void                                jo_3d_orbit_camera_get_axes(const jo_3d_orbit_camera * const cam, jo_vector_fixed * const right,
                                                                jo_vector_fixed * const down, jo_vector_fixed * const forward);

/** @brief Look at the scene from an orbit camera (jo_3d_camera_look_at() from its position to its target)
 *  @param cam Orbit camera
 */
void                                jo_3d_orbit_camera_look_at(const jo_3d_orbit_camera * const cam);

/*
███████╗████████╗ █████╗ ████████╗██╗███████╗████████╗██╗ ██████╗███████╗
██╔════╝╚══██╔══╝██╔══██╗╚══██╔══╝██║██╔════╝╚══██╔══╝██║██╔════╝██╔════╝
███████╗   ██║   ███████║   ██║   ██║███████╗   ██║   ██║██║     ███████╗
╚════██║   ██║   ██╔══██║   ██║   ██║╚════██║   ██║   ██║██║     ╚════██║
███████║   ██║   ██║  ██║   ██║   ██║███████║   ██║   ██║╚██████╗███████║
╚══════╝   ╚═╝   ╚═╝  ╚═╝   ╚═╝   ╚═╝╚══════╝   ╚═╝   ╚═╝ ╚═════╝╚══════╝

*/

/** @brief Get polygon count (visible and not visible)
 *  @warning This function must be called after display polygons
 *  @return polygon count
 */
static  __jo_force_inline unsigned int       jo_3d_get_polygon_count(void)
{
    return (__jo_3d_polygon_count);
}

/** @brief Get the polygon count of the frame before (visible and not visible): its whole count, whenever it is read
 *  @return polygon count
 */
static  __jo_force_inline unsigned int       jo_3d_get_last_frame_polygon_count(void)
{
    return (__jo_3d_last_frame_polygon_count);
}

/** @brief Get vertice count
 *  @warning This function must be called after display polygons
 *  @return vertice count
 */
static  __jo_force_inline unsigned int       jo_3d_get_vertices_count(void)
{
    return (__jo_3d_vertice_count);
}

/** @brief Get displayed polygon count
 *  @warning This function must be called after display polygons
 *  @return polygon count
 */
static  __jo_force_inline unsigned int       jo_3d_get_displayed_polygon_count(void)
{
#ifdef JO_PC
    return ((unsigned int)__jo_pc_commands(__jo_3d_displayed_polygon_count));
#else
    return (__jo_3d_displayed_polygon_count);
#endif
}

/*
 ██████╗██████╗ ███████╗ █████╗ ████████╗███████╗    ███████╗██╗███╗   ███╗██████╗ ██╗     ███████╗
██╔════╝██╔══██╗██╔════╝██╔══██╗╚══██╔══╝██╔════╝    ██╔════╝██║████╗ ████║██╔══██╗██║     ██╔════╝
██║     ██████╔╝█████╗  ███████║   ██║   █████╗      ███████╗██║██╔████╔██║██████╔╝██║     █████╗
██║     ██╔══██╗██╔══╝  ██╔══██║   ██║   ██╔══╝      ╚════██║██║██║╚██╔╝██║██╔═══╝ ██║     ██╔══╝
╚██████╗██║  ██║███████╗██║  ██║   ██║   ███████╗    ███████║██║██║ ╚═╝ ██║██║     ███████╗███████╗
 ╚═════╝╚═╝  ╚═╝╚══════╝╚═╝  ╚═╝   ╚═╝   ╚══════╝    ╚══════╝╚═╝╚═╝     ╚═╝╚═╝     ╚══════╝╚══════╝

 ██████╗ ██████╗      ██╗███████╗ ██████╗████████╗
██╔═══██╗██╔══██╗     ██║██╔════╝██╔════╝╚══██╔══╝
██║   ██║██████╔╝     ██║█████╗  ██║        ██║
██║   ██║██╔══██╗██   ██║██╔══╝  ██║        ██║
╚██████╔╝██████╔╝╚█████╔╝███████╗╚██████╗   ██║
 ╚═════╝ ╚═════╝  ╚════╝ ╚══════╝ ╚═════╝   ╚═╝

*/

/** @brief Create a mesh programmatically from vertices
 *  @param quad_count Quad count (Quad count == Polygon count)
 *  @param vertices An array of jo_vertice (4 * quad_count)
 *  @param normals An array of jo_vector (quad_count)
 *  @return The mesh
 *  @remarks The return type can be casted to (jo_3d_mesh *)
 *  @remarks Returns JO_NULL if out of memory. The polygons are white by default
 */
jo_3d_mesh       *jo_3d_create_mesh_from_vertices_and_normals(const unsigned int quad_count, jo_vertice * const vertices, jo_vector * const normals);

/** @brief Compute the normal of each polygon of a mesh from its vertices (the light, the environment mapping)
 *  @param mesh The mesh (its vertices set)
 *  @remarks Unit vectors: the cross product of the diagonals of each quad, toward the side from which its corners turn
 *  clockwise (its front face). Once, after the vertices are set: not at each frame (a mesh that changes its shape at each
 *  frame: jo_3d_mix_mesh_shapes())
 */
void             jo_3d_compute_mesh_normals(jo_3d_mesh * const mesh);

/** @brief Tell the engine that the game wrote the normals of the polygons of a mesh (jo_3d_polygon.normal) after it was drawn
 *  @param mesh The mesh
 *  @remarks The light measures the normal of a polygon the first time it is lit, then takes it as a unit vector. Without
 *  this call, normals rewritten with another length are lit lighter or darker than they should be. Not needed for normals
 *  that stay unit vectors (a normal mirrored, turned), nor after jo_3d_compute_mesh_normals()
 */
void             jo_3d_mesh_normals_changed(jo_3d_mesh * const mesh);

/** @brief Create a mesh programmatically from vertices
 *  @param quad_count Quad count (Quad count == Polygon count)
 *  @param vertices An array of jo_vertice (4 * quad_count)
 *  @return The mesh
 *  @remarks The return type can be casted to (jo_3d_mesh *)
 */
static  __jo_force_inline jo_3d_mesh       *jo_3d_create_mesh_from_vertices(const unsigned int quad_count, jo_vertice * const vertices)
{
    return (jo_3d_create_mesh_from_vertices_and_normals(quad_count, vertices, JO_NULL));
}

/** @brief Create a mesh programmatically from vertices
 *  @param quad_count Quad count (Quad count == Polygon count)
 *  @return The mesh
 *  @remarks The return type can be casted to (jo_3d_mesh *)
 */
static  __jo_force_inline jo_3d_mesh       *jo_3d_create_mesh(const unsigned int quad_count)
{
    return (jo_3d_create_mesh_from_vertices_and_normals(quad_count, JO_NULL, JO_NULL));
}

/** @brief Create a sphere (UV sphere)
 *  @param radius Radius
 *  @param slices Number of vertical slices (around the Y axis, 3 minimum)
 *  @param stacks Number of horizontal stacks (from the top to the bottom, 2 minimum)
 *  @return The mesh (slices * stacks polygons) or JO_NULL if out of memory
 *  @remarks The polygons are white (see jo_3d_set_mesh_color(), jo_3d_set_mesh_texture(), jo_3d_set_mesh_light(), etc)
 *  @remarks The normals are computed, so the lighting works (see jo_3d_set_mesh_light())
 *  @remarks The polygons near the poles are triangles. The back faces are not drawn (single plane polygons)
 *  @remarks Free the mesh with jo_3d_free_mesh()
 *  @warning The VDP1 draws polygons and not pixels, so keep slices * stacks low (for instance 12 * 8 = 96 polygons)
 */
jo_3d_mesh       *jo_3d_create_sphere(const int radius, const unsigned int slices, const unsigned int stacks);

/** @brief Create a torus (a ring around the Y axis)
 *  @param radius Radius of the ring (from the center to the middle of the tube)
 *  @param tube_radius Radius of the tube
 *  @param segments Number of segments around the ring (3 minimum)
 *  @param sides Number of sides around the tube (3 minimum)
 *  @return The mesh (segments * sides polygons, as many points: shared) or JO_NULL if out of memory
 *  @remarks The polygons are white (see jo_3d_set_mesh_color(), jo_3d_set_mesh_texture(), jo_3d_set_mesh_light(), etc)
 *  @remarks The normals are computed, so the lighting works. The back faces are not drawn (single plane polygons)
 *  @remarks Free the mesh with jo_3d_free_mesh()
 */
jo_3d_mesh       *jo_3d_create_torus(const int radius, const int tube_radius, const unsigned int segments, const unsigned int sides);

/** @brief Free a mesh created with jo_3d_create_mesh()
 *  @param mesh The mesh to free
 *  @remarks The mesh itself is also freed, so don't use it anymore
 */
void                        jo_3d_free_mesh(const jo_3d_mesh * const mesh);

/** @brief Copy the vertex indexes of the polygons apart: the polygon loop reads 8 bytes per polygon instead of the 20 bytes
 *  of a polygon (its normal is read only for the light): fewer cache misses, in the slow memory most of all (the
 *  polygons of a level)
 *  @param pdata Polygon data (a mesh: &mesh->data); called again: the copy is updated
 *  @return false if out of memory or the table of the copies is full (JO_3D_MAX_POLYGON_INDEXES meshes, 3/4 of it):
 *          the indexes of the polygons are read, as before
 *  @remarks The table: 1024 entries by default (768 meshes), JO_3D_MAX_POLYGON_INDEXES in the makefile of the game for
 *           more (a power of 2, up to 65536; 12 bytes per entry, allocated with the first copy)
 *  @remarks 8 bytes per polygon, allocated with jo_malloc() (the high work RAM first). Found by the address of the
 *           polygons: a change of pdata->polygons or of their count drops the copy; a change of the indexes of a polygon
 *           needs this call again
 *  @remarks Freed by jo_3d_free_mesh() and jo_3d_free_model(); see jo_3d_set_model_polygon_indexes() for the models
 */
bool                        jo_3d_set_polygon_indexes(const jo_3d_polygon_data * const pdata);

/** @brief Free the copy of the vertex indexes of jo_3d_set_polygon_indexes() (nothing if there is none)
 *  @param pdata Polygon data
 */
void                        jo_3d_free_polygon_indexes(const jo_3d_polygon_data * const pdata);

#ifdef JO_COMPILE_WITH_3D_CEL_SHADING_SUPPORT

/*
** Cel shading (JO_COMPILE_WITH_3D_CEL_SHADING_MODULE = 1 in the makefile): the light in a few flat bands, and black
** outlines around the objects (their silhouette), as a cartoon
*/

/** @brief The light of the engine (jo_3d_light()) in bands: each lit polygon (JO_3D_USE_LIGHT, the material option
 *  jo_light 1) takes one level for its whole band instead of its own level: flat shades, no gradient. The levels of the
 *  bands are softer than the light (half as far from the color of the polygon: a shadow, not black)
 *  @param count Number of bands: 2 (shadow and light), 3 (shadow, middle, light), up to 32; 0 or 1: no bands (the
 *         levels of the light as without the cel shading)
 *  @remarks All the lit polygons drawn from now on, both CPUs, every way the light is applied (colors, textures with
 *           their gouraud tables of the light, the palette lighting of jo_3d_set_palette_light()). The light is one
 *           level per polygon: a smooth model (many small polygons) gives shapes that follow its curves
 *  @remarks Its cost: one read of a table of 32 bytes for each lit polygon (even without bands, the option compiled)
 */
void                        jo_3d_set_light_bands(const int count);

/** @brief An edge of an outline (see jo_3d_create_outline()): its 2 vertices, its 2 polygons */
typedef struct
{
    unsigned short          a;
    unsigned short          b;
    unsigned short          p;
    unsigned short          q;
}                           jo_3d_outline_edge;

/** @brief The edges of a mesh for its outline (jo_3d_create_outline()) */
typedef struct
{
    jo_3d_outline_edge      *edges;
    unsigned int            edge_count;
    const jo_3d_polygon     *polygons;      // The polygons of the mesh (checked by jo_3d_draw_outline())
    unsigned int            polygon_count;
    unsigned char           *facing;        // Each polygon, each frame: facing the camera or not (internal usage)
}                           jo_3d_outline;

/** @brief Find the edges of a mesh for its outline (when it is loaded: a sort of its edges)
 *  @param pdata Polygon data (a mesh: &mesh->data, a model: &model->mesh->data)
 *  @return The outline (one allocation: 8 bytes per edge, 1 byte per polygon, about 17 bytes per polygon for a closed
 *          mesh), JO_NULL if out of memory or more than 65534 polygons
 *  @remarks An edge is the side of 2 polygons that share its 2 vertices (the vertices welded by the converter, see
 *           jo_model.py); a side of one polygon (an open edge: the end of a part pushed into another one, a leg in a
 *           body) is not outlined. Free it with jo_3d_free_outline()
 */
jo_3d_outline               *jo_3d_create_outline(const jo_3d_polygon_data * const pdata);

/** @brief Free an outline of jo_3d_create_outline()
 *  @param outline Outline (JO_NULL: nothing)
 */
void                        jo_3d_free_outline(jo_3d_outline * const outline);

/** @brief Draw the outline of the object just drawn (jo_3d_mesh_draw(), jo_3d_model_draw(), jo_3d_model_draw_morph(),
 *  jo_3d_model_draw_pose()): VDP1 lines on its silhouette, the edges between a polygon facing the camera and a polygon
 *  facing away
 *  @param outline The outline of the object (jo_3d_create_outline() of its mesh or of its model)
 *  @param color Color of the lines (JO_COLOR_Black for a cartoon)
 *  @param thickness 1 or 2 pixels (2: a polygon one pixel wide for each edge, the same number of commands)
 *  @return The number of lines (one VDP1 command each); 0 if the object of the outline was not drawn just before (out of
 *          the view: see jo_3d_set_model_culling(), or another object drawn after it)
 *  @remarks Master CPU only. It uses the positions on the screen of the vertices of the object (the drawing before, a
 *           vertex animation or a pose included): call it right after the drawing. The lines are sorted a little in
 *           front of the nearest point of the polygon of their edge that faces the camera (over it). The edges with a
 *           vertex behind the near plane or far out of the screen are not drawn
 *  @remarks Cost: the facing of each polygon (a cross product), a test per edge, a command per line (the VDP1 draws a
 *           line about as fast as its length in pixels). The lines take commands of the frame (about a third of the
 *           polygons of a round object, see JO_VDP1_MAX_COMMANDS): when the frame is full, the last lines are not drawn
 */
int                         jo_3d_draw_outline(jo_3d_outline * const outline, const jo_color color, const int thickness);

#endif /* JO_COMPILE_WITH_3D_CEL_SHADING_SUPPORT */

/** @brief Create a four vertices polygon (Quadrilateral shape)
 *  @param quad Address to a jo_3d_quad allocated struct
 *  @param vertices Vertices coords (table of 4 jo_vertice)
 */
void                                jo_3d_create_plane(jo_3d_quad * const quad, jo_vertice * const vertices);

/** @brief Create a cube
 *  @param array Address to a 6 jo_3d_quad allocated struct
 *  @param vertices Vertices coords (table of 24 (6x4) jo_vertice)
 *  @remarks Its 6 quads are drawn by 6 calls (see jo_3d_draw_array()). The same cube as a mesh is drawn about 1.7 times
 *  faster: jo_3d_create_mesh_from_vertices(6, table) with a table of JO_3D_CUBE_VERTICES() (not the table given to this
 *  function: it converts it), then jo_3d_mesh_draw()
 */
void                                jo_3d_create_cube(jo_3d_quad * array, jo_vertice * const vertices);

/** @brief Create a triangle
 *  @param quad Address to a jo_3d_quad allocated struct
 *  @param vertices Vertices coords (table of 3 jo_vertice)
 */
void                                jo_3d_create_triangle(jo_3d_quad * const quad, jo_vertice * const vertices);

/** @brief Get sprite quad
 *  @param sprite_id Sprite Id returned by jo_sprite_add(), jo_sprite_add_tga() or jo_sprite_add_image_pack()
 *  @return Sprite quad
 */
static  __jo_force_inline jo_3d_quad    *jo_3d_get_sprite_quad(const int sprite_id)
{
#ifdef JO_DEBUG
    if (sprite_id < 0 || __JO_SPRITE_IS_MISSING(sprite_id))
        return (JO_NULL);
#endif
    return ((__jo_sprite_quad == JO_NULL || __jo_sprite_quad[sprite_id] == JO_NULL) && !jo_3d_create_sprite_quad(sprite_id) ? JO_NULL : __jo_sprite_quad[sprite_id]);
}

/** @brief Delete sprite quad
 *  @param sprite_id Sprite Id returned by jo_sprite_add(), jo_sprite_add_tga() or jo_sprite_add_image_pack()
 */
void                                    jo_3d_free_sprite_quad(const int sprite_id);

/*
███╗   ███╗███████╗███████╗██╗  ██╗    ████████╗███████╗██╗  ██╗████████╗██╗   ██╗██████╗ ███████╗
████╗ ████║██╔════╝██╔════╝██║  ██║    ╚══██╔══╝██╔════╝╚██╗██╔╝╚══██╔══╝██║   ██║██╔══██╗██╔════╝
██╔████╔██║█████╗  ███████╗███████║       ██║   █████╗   ╚███╔╝    ██║   ██║   ██║██████╔╝█████╗
██║╚██╔╝██║██╔══╝  ╚════██║██╔══██║       ██║   ██╔══╝   ██╔██╗    ██║   ██║   ██║██╔══██╗██╔══╝
██║ ╚═╝ ██║███████╗███████║██║  ██║       ██║   ███████╗██╔╝ ██╗   ██║   ╚██████╔╝██║  ██║███████╗
╚═╝     ╚═╝╚══════╝╚══════╝╚═╝  ╚═╝       ╚═╝   ╚══════╝╚═╝  ╚═╝   ╚═╝    ╚═════╝ ╚═╝  ╚═╝╚══════╝

*/

/** @brief Set a texture on one polygon on the mesh
 *  @param mesh Address to a jo_3d_mesh allocated struct
 *  @param sprite_id Sprite ID
 *  @param index polygon index on the mesh
 *  @remarks The sort of the polygon is kept (see jo_3d_set_mesh_polygon_sort(): the one chosen by the converter of a
 *  model, a decal sorted with the face under it); a polygon that never had a texture or a color: JO_3D_SORT_CENTER
 */
void                                jo_3d_set_mesh_polygon_texture(jo_3d_mesh * const mesh, const int sprite_id, const unsigned int index);

/** @brief Set a texture of 16 colors on one polygon, its colors taken in a bank of 16 colors of a palette (in place of its
 *  color lookup table): a polygon of the palette lighting (see jo_3d_set_palette_light()), or opaque over the half
 *  transparent water (the MSB of the colors of the palette cleared), or the same texture in other colors
 *  @param mesh Address to a jo_3d_mesh allocated struct
 *  @param sprite_id Sprite ID (16 colors: jo_sprite_add_4bits_lut(), jo_sprite_add_image_4bits_lut())
 *  @param palette Palette (jo_create_palette())
 *  @param bank Bank of 16 colors in the palette: 0 to 15 (the pixel of index i: the color bank * 16 + i of the palette)
 *  @param index polygon index on the mesh
 */
void                                jo_3d_set_mesh_polygon_texture_bank(jo_3d_mesh * const mesh, const int sprite_id, const jo_palette * const palette,
                                                                        const int bank, const unsigned int index);

/** @brief Set a texture of 256 colors on one polygon, its colors taken in a palette (its pixel value n: the color n of the
 *  palette): opaque over a see-through bottom where the MSB of the colors is cleared, see jo_vdp2_blend_rgb_sprites_only()
 *  @param mesh Address to a jo_3d_mesh allocated struct
 *  @param sprite_id Sprite ID (256 colors: jo_sprite_add_8bits_image(), jo_level_add_textures8())
 *  @param palette Palette (jo_create_palette(), see jo_level_set_textures8_palette())
 *  @param index polygon index on the mesh
 */
void                                jo_3d_set_mesh_polygon_texture_palette(jo_3d_mesh * const mesh, const int sprite_id, const jo_palette * const palette,
                                                                           const unsigned int index);

/** @brief Set a texture on the mesh
 *  @param mesh Address to a jo_3d_mesh allocated struct
 *  @param sprite_id Sprite ID
 */
void                                jo_3d_set_mesh_texture(jo_3d_mesh * const mesh, const int sprite_id);

/** @brief Set a texture on the quadrilateral
 *  @param quad Address to a jo_3d_quad allocated struct
 *  @param sprite_id Sprite ID
 */
static  __jo_force_inline void      jo_3d_set_texture(jo_3d_quad * const quad, const int sprite_id)
{
    jo_3d_set_mesh_polygon_texture((jo_3d_mesh *)quad, sprite_id, 0);
}

/** @brief Set wireframe mode on the mesh
 *  @param mesh Address to a jo_3d_mesh allocated struct
 *  @param index polygon index on the mesh
 *  @param wireframe True to enable wireframe mode
 */
void                        jo_3d_set_mesh_polygon_wireframe(jo_3d_mesh * const mesh, const unsigned int index, bool wireframe);

/*
   8 BITS PALETTE HANDLING
*/

/** @brief Set a palette on the mesh
 *  @param mesh Address to a jo_3d_mesh allocated struct
 *  @param index polygon index on the mesh
 *  @param palette_id Palette id from jo_create_palette()
 */
static  __jo_force_inline void      jo_3d_set_mesh_polygon_palette(jo_3d_mesh * const mesh, const int palette_id, const unsigned int index)
{
#ifdef JO_DEBUG
    if (__JO_INDEX_IS_WRONG(palette_id, JO_PALETTE_MAX, "palette id") ||
        __JO_INDEX_IS_WRONG(index, mesh->data.polygon_count, "polygon index"))
        return;
#endif
    mesh->data.attributes[index].color = JO_MULT_BY_256(palette_id);
}

/** @brief Set a palette on one polygon on the mesh
 *  @param mesh Address to a jo_3d_mesh allocated struct
 *  @param palette_id Palette id from jo_create_palette()
 */
static  __jo_force_inline void      jo_3d_set_mesh_palette(jo_3d_mesh * const mesh, const int palette_id)
{
    // (once: not an error for each polygon)
#ifdef JO_DEBUG
    if (__JO_INDEX_IS_WRONG(palette_id, JO_PALETTE_MAX, "palette id"))
        return;
#endif
    for (unsigned int i = 0; i < mesh->data.polygon_count; ++i)
        jo_3d_set_mesh_polygon_palette(mesh, palette_id, i);
}

/** @brief Draw the polygons of a 16 colors texture of a mesh with another color lookup table (a palette swap: each car
 *  of a race in its colors, the same pixels in the VRAM)
 *  @param mesh Mesh
 *  @param sprite_id A 16 colors texture with its color lookup table (jo_sprite_add_4bits_lut(), the textures "jo_lut" of
 *  the JOM files)
 *  @param lut A table in the VRAM (jo_sprite_get_lut() of another 16 colors texture), JO_NULL: the table of the texture
 *  @remarks The draws of the mesh take the table set when they are called: set it before each copy of the mesh drawn in its
 *  colors. A polygon drawn with a copy of the table that holds its light (see jo_3d_set_uniform_gouraud_skipped()) gets the
 *  new table without it: load such a model between jo_3d_set_uniform_gouraud_skipped(false) and (true)
 */
static  __jo_force_inline void      jo_3d_set_mesh_texture_lut(jo_3d_mesh * const mesh, const int sprite_id, const jo_color * const lut)
{
    unsigned short                  table;
    unsigned short                  own;
    unsigned int                    i;

    own = __jo_sprite_lut[sprite_id];
    table = lut == (const jo_color *)0 ? own : (unsigned short)JO_DIV_BY_8((unsigned int)lut - JO_VDP1_VRAM);
    for (i = 0; i < mesh->data.polygon_count; ++i)
        if (mesh->data.attributes[i].texture_id == sprite_id &&
            (mesh->data.attributes[i].draw_mode & JO_VDP1_COLOR_MODE_MASK) == JO_VDP1_COLOR_MODE_16_LOOKUP)
            mesh->data.attributes[i].color = table;
}

/** @brief Set a palette on the quadrilateral
 *  @param quad Address to a jo_3d_quad allocated struct
 *  @param palette_id Palette id from jo_create_palette()
 */
static  __jo_force_inline void      jo_3d_set_palette(jo_3d_quad * const quad, const int palette_id)
{
#ifdef JO_DEBUG
    if (__JO_INDEX_IS_WRONG(palette_id, JO_PALETTE_MAX, "palette id"))
        return;
#endif
    quad->attribute.color = JO_MULT_BY_256(palette_id);
}

/** @brief Set a palette on a sprite (3D)
 *  @param sprite_id Sprite Id returned by jo_sprite_add(), jo_sprite_add_tga() or jo_sprite_add_image_pack()
 *  @param palette_id Palette id from jo_create_palette()
 *  @return true if succeeded otherwise false
 */
static  __jo_force_inline bool      jo_3d_set_sprite_palette(const int sprite_id, const int palette_id)
{
#ifdef JO_DEBUG
    if (sprite_id < 0 || __JO_SPRITE_IS_MISSING(sprite_id) || __JO_INDEX_IS_WRONG(palette_id, JO_PALETTE_MAX, "palette id"))
        return (false);
#endif
    if ((__jo_sprite_quad == JO_NULL || __jo_sprite_quad[sprite_id] == JO_NULL) && !jo_3d_create_sprite_quad(sprite_id)) return (false);
    jo_3d_set_palette(__jo_sprite_quad[sprite_id], palette_id);
    return (true);
}

/** @brief Enable/Disable High Speed Shrink on one polygon on the mesh
 *  @param mesh Address to a jo_3d_mesh allocated struct
 *  @param enabled true to enable High Speed Shrink
 *  @param index polygon index on the mesh
 */
void                                jo_3d_set_mesh_polygon_high_speed_shrink(jo_3d_mesh * const mesh, const bool enabled, const unsigned int index);

/** @brief Enable/Disable High Speed Shrink on the mesh
 *  @param mesh Address to a jo_3d_mesh allocated struct
 *  @param enabled true to enable High Speed Shrink
 */
void                                jo_3d_set_mesh_high_speed_shrink(jo_3d_mesh * const mesh, const bool enabled);

/** @brief High speed shrink for every textured polygon drawn from now on (models, meshes, levels), whatever their own
 *  setting (default: on); can be changed at any time (a scene, a view)
 *  @param enabled true: all of them, false: back to their own setting (jo_3d_set_mesh_high_speed_shrink(), the materials
 *  JO_3D_MATERIAL_HIGH_SPEED_SHRINK): a texture whose details of one texel must stay sharp far away (a small text)
 *  @remarks A texture drawn smaller than it is on a line (far away, seen at an angle): the VDP1 reads every other texel
 *  (the even ones) instead of all of them, the line takes about half the time on a console (any shrink, even a small
 *  one). No change for the textures drawn at their size or bigger. The cost: a little less sharp far away, a detail of one
 *  texel (a thin line, a small text) can flicker or vanish between two copies of the mipmaps (jo_3d_set_texture_mipmaps())
 *  @remarks Mednafen draws the picture of the high speed shrink but not its gain: measure on a console
 */
void                                jo_3d_set_high_speed_shrink(const bool enabled);

/*
███╗   ███╗███████╗███████╗██╗  ██╗    ██╗   ██╗███████╗██████╗ ████████╗██╗ ██████╗███████╗       ██╗       ███╗   ██╗ ██████╗ ██████╗ ███╗   ███╗ █████╗ ██╗
████╗ ████║██╔════╝██╔════╝██║  ██║    ██║   ██║██╔════╝██╔══██╗╚══██╔══╝██║██╔════╝██╔════╝       ██║       ████╗  ██║██╔═══██╗██╔══██╗████╗ ████║██╔══██╗██║
██╔████╔██║█████╗  ███████╗███████║    ██║   ██║█████╗  ██████╔╝   ██║   ██║██║     █████╗      ████████╗    ██╔██╗ ██║██║   ██║██████╔╝██╔████╔██║███████║██║
██║╚██╔╝██║██╔══╝  ╚════██║██╔══██║    ╚██╗ ██╔╝██╔══╝  ██╔══██╗   ██║   ██║██║     ██╔══╝      ██╔═██╔═╝    ██║╚██╗██║██║   ██║██╔══██╗██║╚██╔╝██║██╔══██║██║
██║ ╚═╝ ██║███████╗███████║██║  ██║     ╚████╔╝ ███████╗██║  ██║   ██║   ██║╚██████╗███████╗    ██████║      ██║ ╚████║╚██████╔╝██║  ██║██║ ╚═╝ ██║██║  ██║███████╗
╚═╝     ╚═╝╚══════╝╚══════╝╚═╝  ╚═╝      ╚═══╝  ╚══════╝╚═╝  ╚═╝   ╚═╝   ╚═╝ ╚═════╝╚══════╝    ╚═════╝      ╚═╝  ╚═══╝ ╚═════╝ ╚═╝  ╚═╝╚═╝     ╚═╝╚═╝  ╚═╝╚══════╝
*/

/** @brief Set vertice position in mesh
 *  @param mesh Address to a jo_3d_mesh allocated struct
 *  @param x X position
 *  @param y Y position
 *  @param z Z position
 *  @param index vertice index on the mesh (4 vertices for each quad)
 */
static  __jo_force_inline void      jo_3d_set_mesh_vertice(jo_3d_mesh * const mesh, const jo_fixed x, const jo_fixed y, const jo_fixed z, const unsigned int index)
{
#ifdef JO_DEBUG
    if (__JO_INDEX_IS_WRONG(index, mesh->data.point_count, "point index"))
        return;
#endif
    mesh->data.points[index].x = x;
    mesh->data.points[index].y = y;
    mesh->data.points[index].z = z;
}

/** @brief Set quad normal in mesh
 *  @param mesh Address to a jo_3d_mesh allocated struct
 *  @param x X position
 *  @param y Y position
 *  @param z Z position
 *  @param index quad index on the mesh
 */
static  __jo_force_inline void      jo_3d_set_mesh_normal(jo_3d_mesh * const mesh, const jo_fixed x, const jo_fixed y, const jo_fixed z, const unsigned int index)
{
#ifdef JO_DEBUG
    if (__JO_INDEX_IS_WRONG(index, mesh->data.polygon_count, "polygon index"))
        return;
#endif
    mesh->data.polygons[index].normal.x = x;
    mesh->data.polygons[index].normal.y = y;
    mesh->data.polygons[index].normal.z = z;
}

/*
███╗   ███╗███████╗███████╗██╗  ██╗    ██╗     ██╗ ██████╗ ██╗  ██╗████████╗
████╗ ████║██╔════╝██╔════╝██║  ██║    ██║     ██║██╔════╝ ██║  ██║╚══██╔══╝
██╔████╔██║█████╗  ███████╗███████║    ██║     ██║██║  ███╗███████║   ██║
██║╚██╔╝██║██╔══╝  ╚════██║██╔══██║    ██║     ██║██║   ██║██╔══██║   ██║
██║ ╚═╝ ██║███████╗███████║██║  ██║    ███████╗██║╚██████╔╝██║  ██║   ██║
╚═╝     ╚═╝╚══════╝╚══════╝╚═╝  ╚═╝    ╚══════╝╚═╝ ╚═════╝ ╚═╝  ╚═╝   ╚═╝

*/

/** @brief Use a light source
 *  @param x X position of the light source
 *  @param y Y position of the light source
 *  @param z Z position of the light source
 */
static  __jo_force_inline void      jo_3d_light(const int x, const int y, const int z)
{
    jo_pos3D_fixed  p;

    p.x = JO_MULT_BY_65536(x);
    p.y = JO_MULT_BY_65536(y);
    p.z = JO_MULT_BY_65536(z);
    __jo_3d_light(&p);
}

/** @brief Use a light source: its direction as a unit vector
 *  @param x X of the direction (Q16.16)
 *  @param y Y of the direction (Q16.16)
 *  @param z Z of the direction (Q16.16)
 *  @remarks The vector is transformed by the current matrix, so call it after jo_3d_camera_look_at()
 */
static  __jo_force_inline void      jo_3d_light_fixed(const jo_fixed x, const jo_fixed y, const jo_fixed z)
{
    jo_pos3D_fixed  p;

    p.x = x;
    p.y = y;
    p.z = z;
    __jo_3d_light(&p);
}

/** @brief Palette lighting (the light of jo_3d_light() without the RGB colors: the only lighting of the 640 and 704 pixels
 *  modes): a lit polygon of a palette color (or a texture of 16 colors with a color bank) takes the shade of its light,
 *  its color code + shade * stride (shade 0 = the darkest)
 *  @param levels Shades of each color (2 to 32; 0 = off, the default)
 *  @param stride Color codes between 2 shades of a color (the count of jo_palette_set_light_shades(): the same for all the
 *  lit palette polygons)
 *  @remarks In the 640 and 704 pixels modes, the polygons of the RGB textures are not lit (their gouraud shading needs an
 *  RGB frame buffer)
 */
void                                jo_3d_set_palette_light(const int levels, const int stride);

/** @brief The light of jo_3d_light() and the camera in the axes of the current matrix (an object placed by its translate
 *  and rotate): to light an object by hand (see bump.h), or to know where it is seen from
 *  @param light Output: toward the light (unit vector, the vector of jo_3d_light()), JO_NULL: not needed
 *  @param eye Output: position of the camera (units of the object)
 *  @remarks After the translate and rotate of the object, before its draw
 */
void                                jo_3d_get_light_and_eye_in_object(jo_vector_fixed * const light, jo_vector_fixed * const eye);

/** @brief Enable/Disable light on one polygon on the mesh
 *  @param mesh Address to a jo_3d_mesh allocated struct
 *  @param enabled true to enable light support
 *  @param index polygon index on the mesh
 */
void                                jo_3d_set_mesh_polygon_light(jo_3d_mesh * const mesh, const bool enabled, const unsigned int index);

/** @brief Enable/Disable light on the mesh
 *  @param mesh Address to a jo_3d_mesh allocated struct
 *  @param enabled true to enable light support
 */
void                                jo_3d_set_mesh_light(jo_3d_mesh * const mesh, const bool enabled);

#ifdef JO_COMPILE_WITH_3D_SMOOTH_LIGHT_SUPPORT

/** @brief Light a mesh at its vertices: the light of the engine (jo_3d_light()) on each vertex (the mean of the normals of
 *  its lit polygons), blended over each polygon by the gouraud shading of the VDP1 (a round shape without the steps of a
 *  level per polygon). Needs JO_COMPILE_WITH_3D_SMOOTH_LIGHT_MODULE = 1 in the makefile
 *  @param mesh Mesh (its lit polygons: JO_3D_USE_LIGHT, the material option jo_light 1)
 *  @param enabled true: lit at its vertices, false: one level per polygon again
 *  @return false if out of memory (12 bytes per point), of gouraud tables or of meshes (16 at most)
 *  @remarks Each polygon lit with different levels at its vertices takes a gouraud table of the frame (8 bytes of the VRAM
 *           of the VDP1, 3 sets for the frames in progress): the tables of the polygons of the largest mesh are reserved,
 *           jo_3d_set_smooth_light_tables() for more (several objects drawn in a frame). Out of tables: one level per polygon
 *  @remarks The light of 4 vertices per polygon instead of one (about 1.7 times the time of the polygons lit with one level),
 *           by both CPUs. With the cel shading, the vertices take the level of their band
 *           (jo_3d_set_light_bands()): the bands blend over one polygon instead of steps. If all four levels agree,
 *           their common level is used without allocating a Gouraud table for the polygon
 *  @remarks One level per polygon: a matrix that scales the object differently on its axes, the palette lighting
 *           (jo_3d_set_palette_light()), a textured polygon in high
 *           resolution, a shadow. The polygon data drawn must be the one of the mesh (not jo_3d_model_draw_morph() or
 *           jo_3d_model_draw_pose()); jo_3d_free_mesh() stops its light at the vertices
 */
bool                                jo_3d_set_mesh_smooth_light(const jo_3d_mesh * const mesh, const bool enabled);

/** @brief Gouraud tables for the light at the vertices (see jo_3d_set_mesh_smooth_light()): the polygons lit at their
 *  vertices that all the objects drawn in a frame can have (both CPUs)
 *  @param polygons Polygons per frame (only grows: the largest mesh lit at its vertices at least)
 *  @return false if out of VDP1 VRAM (8 bytes x 3 per polygon)
 */
bool                                jo_3d_set_smooth_light_tables(const unsigned int polygons);

#endif

/** @brief Enable/Disable light on the quad
 *  @param quad Address to a jo_3d_quad allocated struct
 *  @param enabled true to enable light support
 */
static  __jo_force_inline void      jo_3d_set_light(jo_3d_quad *const quad, const bool enabled)
{
    jo_3d_set_mesh_polygon_light((jo_3d_mesh *)quad, enabled, 0);
}

/*
████████╗██████╗  █████╗ ███╗   ██╗███████╗██████╗  █████╗ ██████╗ ███████╗███╗   ██╗ ██████╗██╗   ██╗
╚══██╔══╝██╔══██╗██╔══██╗████╗  ██║██╔════╝██╔══██╗██╔══██╗██╔══██╗██╔════╝████╗  ██║██╔════╝╚██╗ ██╔╝
   ██║   ██████╔╝███████║██╔██╗ ██║███████╗██████╔╝███████║██████╔╝█████╗  ██╔██╗ ██║██║      ╚████╔╝
   ██║   ██╔══██╗██╔══██║██║╚██╗██║╚════██║██╔═══╝ ██╔══██║██╔══██╗██╔══╝  ██║╚██╗██║██║       ╚██╔╝
   ██║   ██║  ██║██║  ██║██║ ╚████║███████║██║     ██║  ██║██║  ██║███████╗██║ ╚████║╚██████╗   ██║
   ╚═╝   ╚═╝  ╚═╝╚═╝  ╚═╝╚═╝  ╚═══╝╚══════╝╚═╝     ╚═╝  ╚═╝╚═╝  ╚═╝╚══════╝╚═╝  ╚═══╝ ╚═════╝   ╚═╝

*/

/** @brief Set the sort of a polygon attribute (the other bits of its sort field are kept)
 *  @param attribute Polygon attribute
 *  @param sort JO_3D_SORT_CENTER, JO_3D_SORT_MIN, JO_3D_SORT_MAX or JO_3D_SORT_PREVIOUS
 */
static  __jo_force_inline void      jo_3d_set_attribute_sort(jo_3d_polygon_attribute * const attribute, const unsigned char sort)
{
    attribute->sort = (unsigned char)((attribute->sort & ~JO_3D_SORT_MASK) | (sort & JO_3D_SORT_MASK));
}

/** @brief Set the sort of one polygon on the mesh: the depth that places it in the painter's sort
 *  @param mesh Address to a jo_3d_mesh allocated struct
 *  @param sort JO_3D_SORT_CENTER (default), JO_3D_SORT_MIN, JO_3D_SORT_MAX or JO_3D_SORT_PREVIOUS
 *  @param index polygon index on the mesh
 *  @remarks Near the camera a big textured polygon is drawn in parts: with JO_3D_SORT_CENTER each part is sorted on its
 *  own center, with JO_3D_SORT_MIN and JO_3D_SORT_MAX all the parts take the key of the whole polygon. A floor that must
 *  stay behind the objects on it: JO_3D_SORT_MAX
 *  @remarks jo_3d_set_mesh_polygon_texture() and jo_3d_set_mesh_polygon_color() keep the sort of the polygon
 */
void                                jo_3d_set_mesh_polygon_sort(jo_3d_mesh * const mesh, const unsigned char sort, const unsigned int index);

/** @brief Set the sort of all the polygons on the mesh (see jo_3d_set_mesh_polygon_sort())
 *  @param mesh Address to a jo_3d_mesh allocated struct
 *  @param sort JO_3D_SORT_CENTER (default), JO_3D_SORT_MIN, JO_3D_SORT_MAX or JO_3D_SORT_PREVIOUS
 */
void                                jo_3d_set_mesh_sort(jo_3d_mesh * const mesh, const unsigned char sort);

/** @brief Set the sort of the quadrilateral (see jo_3d_set_mesh_polygon_sort())
 *  @param quad Address to a jo_3d_quad allocated struct
 *  @param sort JO_3D_SORT_CENTER (default), JO_3D_SORT_MIN, JO_3D_SORT_MAX or JO_3D_SORT_PREVIOUS
 */
static  __jo_force_inline void      jo_3d_set_sort(jo_3d_quad * const quad, const unsigned char sort)
{
    jo_3d_set_mesh_polygon_sort((jo_3d_mesh *)quad, sort, 0);
}

/** @brief Enable/Disable transparency on one polygon on the mesh
 *  @param mesh Address to a jo_3d_mesh allocated struct
 *  @param enabled true to enable transparency
 *  @param index polygon index on the mesh
 */
void                                jo_3d_set_mesh_polygon_transparency(jo_3d_mesh * const mesh, const bool enabled, const unsigned int index);

/** @brief Enable/Disable transparency on the mesh
 *  @param mesh Address to a jo_3d_mesh allocated struct
 *  @param enabled true to enable transparency
 */
void                                jo_3d_set_mesh_transparency(jo_3d_mesh * const mesh, const bool enabled);

/** @brief Enable/Disable transparency on the quadrilateral
 *  @param quad Address to a jo_3d_quad allocated struct
 *  @param enabled true to enable transparency
 */
static  __jo_force_inline void      jo_3d_set_transparency(jo_3d_quad *const quad, const bool enabled)
{
    jo_3d_set_mesh_polygon_transparency((jo_3d_mesh *)quad, enabled, 0);
}

/******************************************************
*              SCREEN DOORS TRANSPARENCY
*******************************************************/

/** @brief Enable/Disable screen doors transparency on one polygon on the mesh
 *  @param mesh Address to a jo_3d_mesh allocated struct
 *  @param enabled true to enable screen doors transparency
 *  @param index polygon index on the mesh
 */
void                                jo_3d_set_mesh_polygon_screen_doors(jo_3d_mesh * const mesh, const bool enabled, const unsigned int index);

/** @brief Enable/Disable screen doors transparency on the mesh
 *  @param mesh Address to a jo_3d_mesh allocated struct
 *  @param enabled true to enable screen doors transparency
 */
void                                jo_3d_set_mesh_screen_doors(jo_3d_mesh * const mesh, const bool enabled);

/** @brief Enable/Disable screen doors transparency on the quad
 *  @param quad Address to a jo_3d_quad allocated struct
 *  @param enabled true to enable screen doors transparency
 */
static  __jo_force_inline void      jo_3d_set_screen_doors(jo_3d_quad *const quad, const bool enabled)
{
    jo_3d_set_mesh_polygon_screen_doors((jo_3d_mesh *)quad, enabled, 0);
}

/******************************************************
*                  GOURAUD SHADING
*******************************************************/

/** @brief Give a gouraud table to one polygon of the mesh (the color of each of its 4 vertices is added to its color)
 *  @param mesh Address to a jo_3d_mesh allocated struct
 *  @param table Address / 8 of the table (see jo_3d_add_gouraud_tables()), JO_VDP1_NO_GOURAUD: no gouraud shading
 *  @param index polygon index on the mesh
 *  @remarks The light of the mesh (jo_3d_set_mesh_light()) writes its own tables: don't use both on a polygon
 */
void                                jo_3d_set_mesh_polygon_gouraud(jo_3d_mesh * const mesh, const unsigned short table, const unsigned int index);

/** @brief Gouraud shading of the whole mesh: one table of 4 colors per polygon (a color per vertex, in the order of the
 *  vertices of the polygon), added to the VRAM (see jo_3d_add_gouraud_tables())
 *  @param mesh Address to a jo_3d_mesh allocated struct
 *  @param tables Colors: 4 per polygon (JO_COLOR_SATURN_RGB(16, 16, 16): the color of the polygon unchanged; the
 *  gouraud shading doesn't saturate: a component over 31 wraps around to the dark)
 *  @return Address / 8 of the first table (the table of the polygon i: + i, to change its colors later), 0 if out of memory
 */
unsigned short                      jo_3d_set_mesh_gouraud(jo_3d_mesh * const mesh, const jo_color * const tables);

#ifdef JO_COMPILE_WITH_3D_FOG_SUPPORT
/*
███████╗ ██████╗  ██████╗
██╔════╝██╔═══██╗██╔════╝
█████╗  ██║   ██║██║  ███╗
██╔══╝  ██║   ██║██║   ██║
██║     ╚██████╔╝╚██████╔╝
╚═╝      ╚═════╝  ╚═════╝

** Fog of the 3D polygons: each vertex goes toward the color of the fog with its depth (the gouraud shading of the VDP1, 4
** colors per polygon). A long polygon (the ground) fades along its length, the light of a polygon fades in the fog, and a
** textured polygon goes toward the fog color from the mean color of its texture: the result is the mix of the two colors,
** not a color added to the texture. Beyond the end of the fog the polygons can be dropped (the VDP1 doesn't draw them).
** The polygons of the RGB and 16 colors with a table textures, and of the RGB colors (not the palettes), in the 320 and 352
** pixels modes (the gouraud shading needs an RGB frame buffer). Not the sprites drawn in 3D (see jo_3d_set_fade_distances())
** JO_COMPILE_WITH_3D_FOG_MODULE = 1 in the makefile of the game (off: no code of the fog, nothing tested while drawing)
*/

/** @brief Shape of the fog between its start and its end (see jo_3d_set_fog_curve()) */
typedef enum
{
    JO_3D_FOG_LINEAR = 0,       // As much fog for each unit of distance
    JO_3D_FOG_SMOOTH,           // Starts and ends softly (no line at the start or at the end)
    JO_3D_FOG_EXPONENTIAL,      // Thick soon after the start, as a real fog
    JO_3D_FOG_SQUARED           // Clear long after the start, thick near the end
}                                   jo_3d_fog_curve;

/** @brief Steps of a curve of the fog (see jo_3d_set_fog_custom_curve()): its values at the start, after each step and at the end */
# define JO_3D_FOG_CURVE_STEPS              (16)
# define JO_3D_FOG_CURVE_POINTS             (JO_3D_FOG_CURVE_STEPS + 1)
/** @brief Fog factor of the color of the fog only (see jo_3d_get_fog_factor()) */
# define JO_3D_FOG_OPAQUE                   (256)
/** @brief Polygons in the fog per frame by default (see jo_3d_set_fog()) */
# define JO_3D_FOG_DEFAULT_POLYGONS         (512)

/** @brief Fog of the 3D polygons
 *  @param color RGB color of the fog (JO_COLOR_RGB(), JO_COLOR_SATURN_RGB()): the color of the back screen too, often
 *  (jo_core_init(), or a background of the same color)
 *  @param start Depth where the fog starts (world units, Q16.16)
 *  @param end Depth where only the fog is seen (world units, Q16.16, at least 1 unit after start)
 *  @param max_polygons Polygons in the fog in a frame (both CPUs): each one has a gouraud table in the VDP1 VRAM (8 bytes,
 *  JO_COMPILE_WITH_DUAL_CPU_SUPPORT: 3 frames of tables, else 2), JO_3D_FOG_DEFAULT_POLYGONS. Beyond, a polygon takes the
 *  same fog on its 4 vertices, in grey (see jo_3d_get_fog_polygon_count())
 *  @return false if end < start + 1 unit or out of VDP1 memory (no fog then)
 *  @remarks The tables are taken in the memory of the sprites the first time (jo_3d_set_fog() again with more polygons
 *  takes new ones: the old ones are given back if they are the last sprite). The slave CPU takes the fog at jo_3d_slave_begin()
 *  @remarks A polygon with a vertex beyond start costs more CPU time than the others (the colors of its 4 vertices, a gouraud
 *  table): a start far enough saves time
 */
bool                                jo_3d_set_fog(const jo_color color, const jo_fixed start, const jo_fixed end, const unsigned int max_polygons);

/** @brief Stop the fog (see jo_3d_set_fog()): its gouraud tables stay reserved for the next jo_3d_set_fog() */
void                                jo_3d_disable_fog(void);

/** @brief Shape of the fog between its start and its end (JO_3D_FOG_LINEAR by default)
 *  @param curve JO_3D_FOG_LINEAR, JO_3D_FOG_SMOOTH, JO_3D_FOG_EXPONENTIAL or JO_3D_FOG_SQUARED
 */
void                                jo_3d_set_fog_curve(const jo_3d_fog_curve curve);

/** @brief Shape of the fog given by its values (see jo_3d_set_fog_curve())
 *  @param factors JO_3D_FOG_CURVE_POINTS fog factors from the start to the end, each step a 16th of the distance (0: no fog,
 *  JO_3D_FOG_OPAQUE: the fog color only; a value over JO_3D_FOG_OPAQUE is JO_3D_FOG_OPAQUE)
 */
void                                jo_3d_set_fog_custom_curve(const unsigned short factors[JO_3D_FOG_CURVE_POINTS]);

/** @brief Drop the polygons beyond the end of the fog (all their vertices): the VDP1 doesn't draw them (true by default).
 *  The back of the screen must be of the color of the fog then
 *  @param enabled true to drop them, false to draw them in the color of the fog
 */
void                                jo_3d_set_fog_culling(const bool enabled);

/** @brief Fog factor of a depth (the fog of a sprite, of a screen of the VDP2 at this distance...)
 *  @param depth Depth (world units, Q16.16)
 *  @return 0 (no fog) to JO_3D_FOG_OPAQUE (the fog color only), 0 when there is no fog
 */
int                                 jo_3d_get_fog_factor(const jo_fixed depth);

/** @brief Polygons that had a gouraud table of the fog in the last frame (both CPUs, see jo_3d_set_fog())
 *  @return The count: when it reaches the max_polygons of jo_3d_set_fog(), some polygons had a grey fog
 */
unsigned int                        jo_3d_get_fog_polygon_count(void);
#endif /* JO_COMPILE_WITH_3D_FOG_SUPPORT */

/*
 ██████╗ ██████╗ ██╗      ██████╗ ██████╗ ███████╗
██╔════╝██╔═══██╗██║     ██╔═══██╗██╔══██╗██╔════╝
██║     ██║   ██║██║     ██║   ██║██████╔╝███████╗
██║     ██║   ██║██║     ██║   ██║██╔══██╗╚════██║
╚██████╗╚██████╔╝███████╗╚██████╔╝██║  ██║███████║
 ╚═════╝ ╚═════╝ ╚══════╝ ╚═════╝ ╚═╝  ╚═╝╚══════╝

*/

/** @brief Set the color on one polygon on the mesh with wireframe option
 *  @param mesh Address to a jo_3d_mesh allocated struct
 *  @param color Color
 *  @param index polygon index on the mesh
 *  @param wireframe True to display only the edge of polygons
 *  @remarks The sort of the polygon is kept (see jo_3d_set_mesh_polygon_texture())
 */
void                                jo_3d_set_mesh_polygon_color_ex(jo_3d_mesh * const mesh, const jo_color color, const unsigned int index, bool wireframe);

/** @brief Draw one polygon of a mesh on its front face only (its corners clockwise on the screen), or on both faces
 *  @param mesh Address to a jo_3d_mesh allocated struct
 *  @param single true: its front face only; false: both faces (the default of jo_3d_create_mesh())
 *  @param index polygon index on the mesh
 *  @remarks Two polygons back to back, each on its front face, give a thin part two colors (the light of each side)
 */
static  __jo_force_inline void      jo_3d_set_mesh_polygon_single_plane(jo_3d_mesh * const mesh, const bool single, const unsigned int index)
{
    mesh->data.attributes[index].plane = single ? JO_3D_SINGLE_PLANE : JO_3D_DUAL_PLANE;
}

/** @brief Set the color on one polygon on the mesh
 *  @param mesh Address to a jo_3d_mesh allocated struct
 *  @param color Color
 *  @param index polygon index on the mesh
 */
static  __jo_force_inline void      jo_3d_set_mesh_polygon_color(jo_3d_mesh * const mesh, const jo_color color, const unsigned int index)
{
    jo_3d_set_mesh_polygon_color_ex(mesh, color, index, false);
}

/** @brief Set the color on the mesh
 *  @param mesh Address to a jo_3d_mesh allocated struct
 *  @param color Color
 */
void                                jo_3d_set_mesh_color(jo_3d_mesh * const mesh, const jo_color color);

/** @brief Set the color on the mesh
 *  @param mesh Address to a jo_3d_mesh allocated struct
 *  @param color Color
 *  @param wireframe True to enable wireframe mode
 */
void                                jo_3d_set_mesh_color_ex(jo_3d_mesh * const mesh, const jo_color color, bool wireframe);

/** @brief Set the color on the quadrilateral
 *  @param quad Address to a jo_3d_quad allocated struct
 *  @param color Color
 */
static  __jo_force_inline void      jo_3d_set_color(jo_3d_quad * const quad, const jo_color color)
{
    jo_3d_set_mesh_polygon_color((jo_3d_mesh *)quad, color, 0);
}

/*
███╗   ███╗ █████╗ ████████╗██████╗ ██╗██╗  ██╗
████╗ ████║██╔══██╗╚══██╔══╝██╔══██╗██║╚██╗██╔╝
██╔████╔██║███████║   ██║   ██████╔╝██║ ╚███╔╝
██║╚██╔╝██║██╔══██║   ██║   ██╔══██╗██║ ██╔██╗
██║ ╚═╝ ██║██║  ██║   ██║   ██║  ██║██║██╔╝ ██╗
╚═╝     ╚═╝╚═╝  ╚═╝   ╚═╝   ╚═╝  ╚═╝╚═╝╚═╝  ╚═╝
*/

/** @brief Push 3D matrix
 */
void                                jo_3d_push_matrix(void);

/** @brief Pop 3D matrix
 */
void                                jo_3d_pop_matrix(void);

/*
███╗   ███╗ █████╗ ████████╗██████╗ ██╗██╗  ██╗    ██████╗  ██████╗ ████████╗ █████╗ ████████╗██╗ ██████╗ ███╗   ██╗
████╗ ████║██╔══██╗╚══██╔══╝██╔══██╗██║╚██╗██╔╝    ██╔══██╗██╔═══██╗╚══██╔══╝██╔══██╗╚══██╔══╝██║██╔═══██╗████╗  ██║
██╔████╔██║███████║   ██║   ██████╔╝██║ ╚███╔╝     ██████╔╝██║   ██║   ██║   ███████║   ██║   ██║██║   ██║██╔██╗ ██║
██║╚██╔╝██║██╔══██║   ██║   ██╔══██╗██║ ██╔██╗     ██╔══██╗██║   ██║   ██║   ██╔══██║   ██║   ██║██║   ██║██║╚██╗██║
██║ ╚═╝ ██║██║  ██║   ██║   ██║  ██║██║██╔╝ ██╗    ██║  ██║╚██████╔╝   ██║   ██║  ██║   ██║   ██║╚██████╔╝██║ ╚████║
╚═╝     ╚═╝╚═╝  ╚═╝   ╚═╝   ╚═╝  ╚═╝╚═╝╚═╝  ╚═╝    ╚═╝  ╚═╝ ╚═════╝    ╚═╝   ╚═╝  ╚═╝   ╚═╝   ╚═╝ ╚═════╝ ╚═╝  ╚═══╝

*/

/** @brief Rotate 3D matrix using degree
 *  @param x X Angle in degree
 *  @param y Y Angle in degree
 *  @param z Z Angle in degree
 */
static  __jo_force_inline void      jo_3d_rotate_matrix(short x, short y, short z)
{
    __jo_3d_rotate(JO_3D_AXIS_X, jo_DEGtoANG_int(x));
    __jo_3d_rotate(JO_3D_AXIS_Y, jo_DEGtoANG_int(y));
    __jo_3d_rotate(JO_3D_AXIS_Z, jo_DEGtoANG_int(z));
}

/** @brief Rotate 3D matrix using degree (X axis)
 *  @param x X Angle in degree
 */
static  __jo_force_inline void      jo_3d_rotate_matrix_x(short x)
{
    __jo_3d_rotate(JO_3D_AXIS_X, jo_DEGtoANG_int(x));
}

/** @brief Rotate 3D matrix using degree (Y axis)
 *  @param y Y Angle in degree
 */
static  __jo_force_inline void      jo_3d_rotate_matrix_y(short y)
{
    __jo_3d_rotate(JO_3D_AXIS_Y, jo_DEGtoANG_int(y));
}

/** @brief Rotate 3D matrix using degree (Z axis)
 *  @param z Z Angle in degree
 */
static  __jo_force_inline void      jo_3d_rotate_matrix_z(short z)
{
    __jo_3d_rotate(JO_3D_AXIS_Z, jo_DEGtoANG_int(z));
}

/** @brief Rotate 3D matrix using radian
 *  @param x X Angle in radian
 *  @param y Y Angle in radian
 *  @param z Z Angle in radian
 */
static  __jo_force_inline void      jo_3d_rotate_matrix_rad(float x, float y, float z)
{
    __jo_3d_rotate(JO_3D_AXIS_X, jo_fixed_rad2ANGLE(jo_float2fixed(x)));
    __jo_3d_rotate(JO_3D_AXIS_Y, jo_fixed_rad2ANGLE(jo_float2fixed(y)));
    __jo_3d_rotate(JO_3D_AXIS_Z, jo_fixed_rad2ANGLE(jo_float2fixed(z)));
}

/** @brief Rotate 3D matrix using radian (X axis)
 *  @param x X Angle in radian
 */
static  __jo_force_inline void      jo_3d_rotate_matrix_rad_x(float x)
{
    __jo_3d_rotate(JO_3D_AXIS_X, jo_fixed_rad2ANGLE(jo_float2fixed(x)));
}

/** @brief Rotate 3D matrix using radian (Y axis)
 *  @param y Y Angle in radian
 */
static  __jo_force_inline void      jo_3d_rotate_matrix_rad_y(float y)
{
    __jo_3d_rotate(JO_3D_AXIS_Y, jo_fixed_rad2ANGLE(jo_float2fixed(y)));
}

/** @brief Rotate 3D matrix using radian (Z axis)
 *  @param z Z Angle in radian
 */
static  __jo_force_inline void      jo_3d_rotate_matrix_rad_z(float z)
{
    __jo_3d_rotate(JO_3D_AXIS_Z, jo_fixed_rad2ANGLE(jo_float2fixed(z)));
}

/** @brief Rotate 3D matrix using jo_angle (0x10000 = 360 degrees: a fraction of degree, no float)
 *  @param x X Angle
 *  @param y Y Angle
 *  @param z Z Angle
 *  @remarks Same order as jo_3d_rotate_matrix(): X, then Y, then Z
 */
static  __jo_force_inline void      jo_3d_rotate_matrix_angle(const jo_angle x, const jo_angle y, const jo_angle z)
{
    __jo_3d_rotate(JO_3D_AXIS_X, x);
    __jo_3d_rotate(JO_3D_AXIS_Y, y);
    __jo_3d_rotate(JO_3D_AXIS_Z, z);
}

/** @brief Rotate 3D matrix using jo_angle (X axis)
 *  @param x X Angle (0x10000 = 360 degrees)
 */
static  __jo_force_inline void      jo_3d_rotate_matrix_angle_x(const jo_angle x)
{
    __jo_3d_rotate(JO_3D_AXIS_X, x);
}

/** @brief Rotate 3D matrix using jo_angle (Y axis)
 *  @param y Y Angle (0x10000 = 360 degrees)
 */
static  __jo_force_inline void      jo_3d_rotate_matrix_angle_y(const jo_angle y)
{
    __jo_3d_rotate(JO_3D_AXIS_Y, y);
}

/** @brief Rotate 3D matrix using jo_angle (Z axis)
 *  @param z Z Angle (0x10000 = 360 degrees)
 */
static  __jo_force_inline void      jo_3d_rotate_matrix_angle_z(const jo_angle z)
{
    __jo_3d_rotate(JO_3D_AXIS_Z, z);
}

/** @brief Rotate 3D matrix around any axis: a wheel on a leaning shaft, a shard that tumbles, a door on a slope
 *  @param axis Direction of the axis (unit vector: jo_vector_fixed_normalize()), through the origin of the object
 *  @param angle Angle (0x10000 = 360 degrees), the same way as jo_3d_rotate_matrix_angle_x() for the axis (1, 0, 0)
 *  @remarks Slower than a rotation around X, Y or Z (a whole product of matrices): use these ones when the axis is one of them
 */
void                                jo_3d_rotate_matrix_axis(const jo_pos3D_fixed * const axis, const jo_angle angle);

/*
███╗   ███╗ █████╗ ████████╗██████╗ ██╗██╗  ██╗    ████████╗██████╗  █████╗ ███╗   ██╗███████╗██╗      █████╗ ████████╗██╗ ██████╗ ███╗   ██╗
████╗ ████║██╔══██╗╚══██╔══╝██╔══██╗██║╚██╗██╔╝    ╚══██╔══╝██╔══██╗██╔══██╗████╗  ██║██╔════╝██║     ██╔══██╗╚══██╔══╝██║██╔═══██╗████╗  ██║
██╔████╔██║███████║   ██║   ██████╔╝██║ ╚███╔╝        ██║   ██████╔╝███████║██╔██╗ ██║███████╗██║     ███████║   ██║   ██║██║   ██║██╔██╗ ██║
██║╚██╔╝██║██╔══██║   ██║   ██╔══██╗██║ ██╔██╗        ██║   ██╔══██╗██╔══██║██║╚██╗██║╚════██║██║     ██╔══██║   ██║   ██║██║   ██║██║╚██╗██║
██║ ╚═╝ ██║██║  ██║   ██║   ██║  ██║██║██╔╝ ██╗       ██║   ██║  ██║██║  ██║██║ ╚████║███████║███████╗██║  ██║   ██║   ██║╚██████╔╝██║ ╚████║
╚═╝     ╚═╝╚═╝  ╚═╝   ╚═╝   ╚═╝  ╚═╝╚═╝╚═╝  ╚═╝       ╚═╝   ╚═╝  ╚═╝╚═╝  ╚═╝╚═╝  ╚═══╝╚══════╝╚══════╝╚═╝  ╚═╝   ╚═╝   ╚═╝ ╚═════╝ ╚═╝  ╚═══╝

*/

/** @brief Translate 3D matrix (using floating numbers)
 *  @param x X Position
 *  @param y Y Position
 *  @param z Z Position
 */
static  __jo_force_inline void      jo_3d_translate_matrixf(float x, float y, float z)
{
    __jo_3d_translate(jo_float2fixed(x), jo_float2fixed(y), jo_float2fixed(z));
}

/** @brief Translate 3D matrix
 *  @param x X Position
 *  @param y Y Position
 *  @param z Z Position
 */
static  __jo_force_inline void      jo_3d_translate_matrix_fixed(jo_fixed x, jo_fixed y, jo_fixed z)
{
    __jo_3d_translate(x, y, z);
}

/** @brief Translate 3D matrix
 *  @param x X Position
 *  @param y Y Position
 *  @param z Z Position
 */
static  __jo_force_inline void      jo_3d_translate_matrix(int x, int y, int z)
{
    __jo_3d_translate(jo_int2fixed(x), jo_int2fixed(y), jo_int2fixed(z));
}

/** @brief Translate 3D matrix (X axis)
 *  @param x X Position
 */
static  __jo_force_inline void      jo_3d_translate_matrix_x(int x)
{
    __jo_3d_translate(jo_int2fixed(x), 0, 0);
}

/** @brief Translate 3D matrix (Y axis)
 *  @param y Y Position
 */
static  __jo_force_inline void      jo_3d_translate_matrix_y(int y)
{
    __jo_3d_translate(0, jo_int2fixed(y), 0);
}

/** @brief Translate 3D matrix (Z axis)
 *  @param z Z Position
 */
static  __jo_force_inline void      jo_3d_translate_matrix_z(int z)
{
    __jo_3d_translate(0, 0, jo_int2fixed(z));
}

/*
██████╗ ██████╗  █████╗ ██╗    ██╗██╗███╗   ██╗ ██████╗
██╔══██╗██╔══██╗██╔══██╗██║    ██║██║████╗  ██║██╔════╝
██║  ██║██████╔╝███████║██║ █╗ ██║██║██╔██╗ ██║██║  ███╗
██║  ██║██╔══██╗██╔══██║██║███╗██║██║██║╚██╗██║██║   ██║
██████╔╝██║  ██║██║  ██║╚███╔███╔╝██║██║ ╚████║╚██████╔╝
╚═════╝ ╚═╝  ╚═╝╚═╝  ╚═╝ ╚══╝╚══╝ ╚═╝╚═╝  ╚═══╝ ╚═════╝

*/

/** @brief Draw a quadrilateral
 *  @param quad Address to a jo_3d_quad allocated struct
 *  @remarks Each call transforms its vertices and prepares its drawing: the quads of an object are drawn faster as one
 *  mesh (jo_3d_mesh_draw())
 */
static  __jo_force_inline void      jo_3d_draw(jo_3d_quad *const quad)
{
#ifdef JO_DEBUG
    if (quad == JO_NULL)
    {
        jo_core_error("quad is null");
        return;
    }
#endif
    __jo_3d_draw(&quad->data);
}

/** @brief Draw a mesh
 *  @param mesh Address to a jo_3d_mesh allocated struct
 */
static  __jo_force_inline void      jo_3d_mesh_draw(jo_3d_mesh *const mesh)
{
#ifdef JO_DEBUG
    if (mesh == JO_NULL)
    {
        jo_core_error("mesh is null");
        return;
    }
#endif
    __jo_3d_draw(&mesh->data);
}

/** @brief Draw some ranges of polygons of a mesh, without copying them (the points are transformed once)
 *  @param mesh Mesh
 *  @param point_count Number of points used by these polygons (the first points of the mesh are transformed). With all the
 *         points of the mesh, the points used by a few polygons are searched (only these ones are transformed); with fewer
 *         points, they are all transformed (the caller knows the points of its ranges)
 *  @param ranges Ranges of polygons
 *  @param range_count Number of ranges
 *  @return false if the VDP1 command table is full or a polygon uses a point after point_count
 */
static  __jo_force_inline bool      jo_3d_mesh_draw_ranges(const jo_3d_mesh * const mesh, const unsigned int point_count,
                                                           const jo_3d_polygon_range * const ranges, const int range_count)
{
    return (__jo_3d_draw_ranges(&mesh->data, point_count, ranges, range_count));
}

/** @brief Draw some ranges of polygons of a mesh whose points are known too: only these points are transformed (the part of
 *  a grid in the field of view: a range of points per row, not all the points between the first and the last one)
 *  @param mesh Mesh
 *  @param points Ranges of points (first, count): all the points used by the polygons of the ranges
 *  @param point_range_count Number of ranges of points
 *  @param ranges Ranges of polygons
 *  @param range_count Number of ranges of polygons
 *  @return false if the VDP1 command table is full
 *  @warning A polygon that uses a point out of the ranges is drawn with an old position of this point
 */
bool                                jo_3d_mesh_draw_points_ranges(const jo_3d_mesh * const mesh, const jo_3d_polygon_range * const points,
                                                                  const int point_range_count, const jo_3d_polygon_range * const ranges,
                                                                  const int range_count);

/** @brief Add polygons to a list of ranges (see jo_3d_mesh_draw_ranges()): joined to the last range when they follow it
 *  @param ranges Ranges (room for one more)
 *  @param range_count Number of ranges (updated)
 *  @param first First polygon
 *  @param count Number of polygons (0 or less: nothing added)
 */
static  __jo_force_inline void      jo_3d_add_polygon_range(jo_3d_polygon_range * const ranges, int * const range_count, const int first,
                                                            const int count)
{
    if (count <= 0)
        return;
    if (*range_count > 0 && ranges[*range_count - 1].first + ranges[*range_count - 1].count == first)
    {
        ranges[*range_count - 1].count += (unsigned short)count;
        return;
    }
    ranges[*range_count].first = (unsigned short)first;
    ranges[*range_count].count = (unsigned short)count;
    ++*range_count;
}

/** @brief Get polygon count on the mesh
 *  @param mesh Address to a jo_3d_mesh allocated struct
 *  @return polygon count
 */
static  __jo_force_inline unsigned int       jo_3d_get_mesh_polygon_count(jo_3d_mesh * const mesh)
{
    return mesh->data.polygon_count;
}

/** @brief Internal usage for polygon display
 *  @warning Don't use it
 */
static __jo_force_inline void       __jo_poylgon_draw_iterator(jo_node *node)
{
    jo_3d_draw((jo_3d_quad *)node->data.ptr);
}

/** @brief Draw a list of quadrilateral
 *  @param list List of quadrilateral
 */
static  __jo_force_inline void      jo_3d_draw_list(jo_list *const list)
{
    jo_list_foreach(list, __jo_poylgon_draw_iterator);
}

/** @brief Draw an array of quadrilateral
 *  @param array Array of quadrilateral
 *  @param array_size Size of the array
 *  @remarks One jo_3d_draw() per quad: the same quads in one mesh (jo_3d_create_mesh_from_vertices(),
 *  jo_3d_mesh_draw()) are drawn about 1.7 times faster (a cube of 6 quads: 11 500 cycles, as a mesh 7 100)
 */
static  __jo_force_inline void      jo_3d_draw_array(jo_3d_quad * const array, int array_size)
{
    while (--array_size >= 0) jo_3d_draw(array + array_size);
}

/** @brief Draw a sprite
 *  @param sprite_id Sprite Id returned by jo_sprite_add(), jo_sprite_add_tga() or jo_sprite_add_image_pack()
 *  @return true if succeeded otherwise false
 *  @remarks A quad of the 3D (it turns with the current matrix): a sprite that faces the camera (particles, items,
 *  trees) costs about a third with jo_3d_draw_billboard() or jo_3d_draw_standing_sprite() (no polygon pipeline)
 */
static  __jo_force_inline bool      jo_3d_draw_sprite(const int sprite_id)
{
    if ((__jo_sprite_quad == JO_NULL || __jo_sprite_quad[sprite_id] == JO_NULL) && !jo_3d_create_sprite_quad(sprite_id)) return (false);
    jo_3d_draw(__jo_sprite_quad[sprite_id]);
    return (true);
}

/** @brief Draw a sprite
 *  @param sprite_id Sprite Id returned by jo_sprite_add(), jo_sprite_add_tga() or jo_sprite_add_image_pack()
 *  @param x X coordinate
 *  @param y Y coordinate
 *  @param z Z coordinate
 */
static  __jo_force_inline void      jo_3d_draw_sprite_at(const int sprite_id, const int x, const int y, const int z)
{
    jo_3d_push_matrix();
    jo_3d_translate_matrix(x, y, z);
    jo_3d_draw_sprite(sprite_id);
    jo_3d_pop_matrix();
}

/** @brief Draw billboard
 *  @param sprite_id Sprite Id returned by jo_sprite_add(), jo_sprite_add_tga() or jo_sprite_add_image_pack()
 *  @param x X coordinate
 *  @param y Y coordinate
 *  @param z Z coordinate
 */
static  __jo_force_inline void      jo_3d_draw_billboard(const int sprite_id, const int x, const int y, const int z)
{
    extern jo_pos3D __jo_sprite_pos;
    __internal_jo_sprite_set_position3D(x, y, z);
    jo_sprite_draw(sprite_id, &__jo_sprite_pos, true, true);
}

/** @brief Draw billboard turned on the screen (a halo that leans with a vehicle in a turn)
 *  @param sprite_id Sprite Id returned by jo_sprite_add(), jo_sprite_add_tga() or jo_sprite_add_image_pack()
 *  @param x X coordinate
 *  @param y Y coordinate
 *  @param z Z coordinate
 *  @param angle Angle on the screen (degrees)
 */
static  __jo_force_inline void      jo_3d_draw_billboard_rotated(const int sprite_id, const int x, const int y, const int z, const int angle)
{
    extern jo_pos3D __jo_sprite_pos;
    __internal_jo_sprite_set_position3D(x, y, z);
    jo_sprite_draw_rotate(sprite_id, &__jo_sprite_pos, angle, true, true);
}

/** @brief Draw billboard with a specific scale
 *  @param sprite_id Sprite Id returned by jo_sprite_add(), jo_sprite_add_tga() or jo_sprite_add_image_pack()
 *  @param x X coordinate
 *  @param y Y coordinate
 *  @param z Z coordinate
 *  @param scale Scale
 */
static  __jo_force_inline void      jo_3d_draw_scaled_billboard(const int sprite_id, const int x, const int y, const int z, const int scale)
{
    if (scale == 1)
        jo_3d_draw_billboard(sprite_id, x, y, z);
    else
    {
        extern jo_pos3D __jo_sprite_pos;
        __internal_jo_sprite_set_position3D(x, y, z);
        jo_fixed previous_scale_x = __jo_sprite_attributes.fixed_scale_x;
        jo_fixed previous_scale_y = __jo_sprite_attributes.fixed_scale_y;
        __jo_sprite_attributes.fixed_scale_x = jo_int2fixed(scale);
        __jo_sprite_attributes.fixed_scale_y = jo_int2fixed(scale);
        jo_sprite_draw(sprite_id, &__jo_sprite_pos, true, true);
        __jo_sprite_attributes.fixed_scale_x = previous_scale_x;
        __jo_sprite_attributes.fixed_scale_y = previous_scale_y;
    }
}

/*
███████╗ ██████╗ █████╗ ██╗     ███████╗
██╔════╝██╔════╝██╔══██╗██║     ██╔════╝
███████╗██║     ███████║██║     █████╗
╚════██║██║     ██╔══██║██║     ██╔══╝
███████║╚██████╗██║  ██║███████╗███████╗
╚══════╝ ╚═════╝╚═╝  ╚═╝╚══════╝╚══════╝

*/

/** @brief Change scale using floating number
 *  @param x X Scale
 *  @param y Y Scale
 *  @param z Z Scale
 */
static  __jo_force_inline void      jo_3d_set_scalef(const float x, const float y, const float z)
{
    __jo_3d_scale(jo_float2fixed(x), jo_float2fixed(y), jo_float2fixed(z));
}

/** @brief Change scale
 *  @param x X Scale
 *  @param y Y Scale
 *  @param z Z Scale
 */
static  __jo_force_inline void      jo_3d_set_scale(const int x, const int y, const int z)
{
    __jo_3d_scale(JO_MULT_BY_65536(x), JO_MULT_BY_65536(y), JO_MULT_BY_65536(z));
}

/** @brief Change scale using fixed number
 *  @param x X Scale
 *  @param y Y Scale
 *  @param z Z Scale
 */
static  __jo_force_inline void      jo_3d_set_scale_fixed(const jo_fixed x, const jo_fixed y, const jo_fixed z)
{
    __jo_3d_scale(x, y, z);
}

/** @brief Scale of 1 (nothing changes): the scale of jo_3d_set_scale() is in the current matrix, jo_3d_pop_matrix()
 *  restores the matrix before it (jo_3d_push_matrix(), jo_3d_set_scale(), draw, jo_3d_pop_matrix())
 */
static  __jo_force_inline void	jo_3d_restore_scale(void)
{
    __jo_3d_scale(JO_NO_ZOOM, JO_NO_ZOOM, JO_NO_ZOOM);
}

/*
██╗    ██╗██╗███╗   ██╗██████╗  ██████╗ ██╗    ██╗       ██╗       ██████╗ ██████╗  ██████╗      ██╗███████╗ ██████╗████████╗██╗ ██████╗ ███╗   ██╗
██║    ██║██║████╗  ██║██╔══██╗██╔═══██╗██║    ██║       ██║       ██╔══██╗██╔══██╗██╔═══██╗     ██║██╔════╝██╔════╝╚══██╔══╝██║██╔═══██╗████╗  ██║
██║ █╗ ██║██║██╔██╗ ██║██║  ██║██║   ██║██║ █╗ ██║    ████████╗    ██████╔╝██████╔╝██║   ██║     ██║█████╗  ██║        ██║   ██║██║   ██║██╔██╗ ██║
██║███╗██║██║██║╚██╗██║██║  ██║██║   ██║██║███╗██║    ██╔═██╔═╝    ██╔═══╝ ██╔══██╗██║   ██║██   ██║██╔══╝  ██║        ██║   ██║██║   ██║██║╚██╗██║
╚███╔███╔╝██║██║ ╚████║██████╔╝╚██████╔╝╚███╔███╔╝    ██████║      ██║     ██║  ██║╚██████╔╝╚█████╔╝███████╗╚██████╗   ██║   ██║╚██████╔╝██║ ╚████║
 ╚══╝╚══╝ ╚═╝╚═╝  ╚═══╝╚═════╝  ╚═════╝  ╚══╝╚══╝     ╚═════╝      ╚═╝     ╚═╝  ╚═╝ ╚═════╝  ╚════╝ ╚══════╝ ╚═════╝   ╚═╝   ╚═╝ ╚═════╝ ╚═╝  ╚═══╝

*/

/** @brief Sets up a window region on the projection surface
 *  @param left
 *  @param top
 *  @param right
 *  @param bottom
 *  @param z_limit
 *  @param center_x
 *  @param center_y
 *  @return false if Failed
 */
static  __jo_force_inline bool      jo_3d_window(const int left, const int top, const int right, const int bottom, const int z_limit, const int center_x, const int center_y)
{
    __jo_vdp1_set_window(left, top, right, bottom, z_limit, center_x, center_y);
    return (true);
}

/** @brief The 3D polygons drawn in the current window are clipped by the VDP1 to its rectangle (user clipping: a mirror,
 *  a rear-view mirror, a view of a split screen), or not (default: the whole screen)
 *  @param clip true: clipped to the rectangle of jo_3d_window()
 *  @remarks With windows apart (jo_3d_set_windows_apart(), set before), a clipped window is a screen of its own: the
 *  polygons are culled, cut and drawn in parts against its rectangle, not against the whole screen (its commands are
 *  relative to its top left corner: the local coordinates of the VDP1, written at the end of the frame: the window must
 *  not change during the frame). Else the polygons are only clipped by the VDP1 to the rectangle of the window at the end
 *  of the frame (a mirror). The window drawn beside the screen (JO_3D_LAYER_WINDOW: the transparency layer, the render to
 *  image) is always a screen of its own
 */
static  __jo_force_inline void      jo_3d_window_clip(const bool clip)
{
    __jo_vdp1_set_window_clip(clip);
}

/** @brief Near window (default) for jo_3d_select_window() */
# define JO_3D_NEAR_WINDOW                  (0)

/** @brief Far window for jo_3d_select_window() */
# define JO_3D_FAR_WINDOW                   (1)

/** @brief Second far window for jo_3d_select_window() (a second mirror) */
# define JO_3D_FAR_WINDOW_2                 (2)

/** @brief Window of the transparency layer (see jo/transparency.h): selected by jo_3d_transparency_begin() */
# define JO_3D_LAYER_WINDOW                 (JO_VDP1_OFF_SCREEN_WINDOW)

/** @brief Select the window used by jo_3d_window() and by the next drawings
 *  @param window JO_3D_NEAR_WINDOW, JO_3D_FAR_WINDOW, JO_3D_FAR_WINDOW_2 or JO_3D_LAYER_WINDOW
 */
static  __jo_force_inline void      jo_3d_select_window(const int window)
{
    __jo_vdp1_select_window(window);
}

/** @brief The windows do not overlap (a split screen: a view per player in its window): the commands of each window are
 *  drawn together, window after window (window 0 first), sorted by depth in their window; else (default) the commands of
 *  all the windows are sorted together by depth (a mirror in the view: its window over the other one)
 *  @param apart true: the windows drawn one after the other
 *  @remarks From the next frame (applied when the commands of a frame are sorted). Mixed by depth, the commands of 2 windows
 *  side by side change the window hundreds of times per frame: each change costs a header of 3 commands in the VRAM
 */
static  __jo_force_inline void      jo_3d_set_windows_apart(const bool apart)
{
    __jo_vdp1_windows_apart = apart;
}

/** @brief Set the perspective angle
 *  @param angle Angle in degree (from 10 to 160)
 */
static  __jo_force_inline void      jo_3d_perspective_angle(const int angle)
{
#ifdef JO_DEBUG
    if (angle < 10 || angle > 160)
        jo_core_error("Valid angle range is 10 to 160");
#endif
    __jo_3d_set_perspective(jo_DEGtoANG_int(angle));
}

/** @brief Set the perspective angle using jo_angle (a fraction of degree, as slPerspective() of the SGL)
 *  @param angle Angle (0x10000 = 360 degrees) from JO_DEG_TO_ANGLE(10) to JO_DEG_TO_ANGLE(160)
 *  @remarks Same as jo_3d_perspective_angle() for a whole degree
 */
static  __jo_force_inline void      jo_3d_set_perspective(const jo_angle angle)
{
#ifdef JO_DEBUG
    if (angle < JO_DEG_TO_ANGLE(10) || angle > JO_DEG_TO_ANGLE(160))
        jo_core_error("Valid angle range is 10 to 160 degrees");
#endif
    __jo_3d_set_perspective(angle);
}

/** @brief Set the display level of the viewing volume
 *  @param level The near plane is at the projection distance / 2^level (see jo_3d_get_projection_distance()): nothing is
 *  drawn nearer. JO_3D_DEFAULT_DISPLAY_LEVEL (4) by default: 10 units in 320 x 224 with the default angle of view
 *  @remarks Breaking change: the default level was 3 (20 units). A game that counted on it (objects hidden when they
 *  come nearer than 20 units) calls jo_3d_display_level(3)
 *  @remarks A polygon cut by the near plane on the screen is seen through and goes through the clipping at each frame
 *  (about a millisecond each): choose a level whose near plane is nearer than the camera can come to a wall (a first
 *  person view), so that the polygons cross it beside the screen
 */
static  __jo_force_inline void      jo_3d_display_level(const unsigned short level)
{
    __jo_vdp1_display_level = level;
    __jo_vdp1_update_near_clip();
}

/** @brief Transform the vertices with the SCU DSP (the third processor of the Saturn)
 *  @param slave_cpu false: for the objects drawn by the master CPU (jo_3d_mesh_draw(), etc), true: for the objects drawn by
 *         the slave CPU (jo_3d_slave_mesh_draw())
 *  @remarks The DSP computes the rotation of the vertices of a batch while the CPU projects the previous batch: the CPU time of
 *           the vertices is about 2 times smaller (the results are the same)
 *  @remarks Only for the vertices in the high work RAM (the DSP can't read the low work RAM) and the objects of 12 vertices or more
 *  @remarks The DSP is used by one CPU only. The program of the DSP is loaded by this function: call it again after using the DSP
 *           for something else (see dsp.h)
 */
void                                jo_3d_enable_dsp(const bool slave_cpu);

/** @brief Stop using the SCU DSP to transform the vertices (see jo_3d_enable_dsp()) */
void                                jo_3d_disable_dsp(void);

/** @brief Biggest guard band around the screen (pixels): the coordinates of the VDP1 are limited */
# define JO_3D_MAX_GUARD_BAND               (512)
/** @brief Default guard band around the screen (pixels, see jo_3d_set_guard_band()): only the polygons that go very far outside
 *  of the screen are clipped by the CPU */
# define JO_3D_DEFAULT_GUARD_BAND           (JO_3D_MAX_GUARD_BAND)

/** @brief Guard band (internal engine usage, see jo_3d_set_guard_band()) */
extern int                          __jo_3d_guard_band;

/** @brief Set the guard band around the screen used by the clipping of the polygons drawn after this call
 *  @param pixels Distance outside of the screen (0 to JO_3D_MAX_GUARD_BAND pixels). A polygon without texture that goes further is
 *  clipped by the CPU (at the edges of the screen), a polygon that stays inside is drawn by the VDP1 as it is
 *  @remarks The VDP1 also spends time on the pixels outside of the screen: a small guard band (64 pixels for instance) saves VDP1 time,
 *  a big one saves CPU time
 *  @remarks A textured polygon is cut only beyond JO_3D_MAX_GUARD_BAND: each part gets its exact piece of the texture, it costs
 *  much more CPU time than the VDP1 spends on the pixels outside of the screen. With fewer parts (see jo_3d_set_fewer_parts()),
 *  the textured polygons too are cut beyond this guard band
 *  @remarks The default is JO_3D_DEFAULT_GUARD_BAND (only the polygons too big for the VDP1 are clipped).
 *  The guard band isn't reset at the end of the frame
 */
static  __jo_force_inline void      jo_3d_set_guard_band(const int pixels)
{
    __jo_3d_guard_band = pixels < 0 ? 0 : (pixels > JO_3D_MAX_GUARD_BAND ? JO_3D_MAX_GUARD_BAND : pixels);
}

/** @brief Wireframe mode: the polygons and the standing sprites (distorted sprites) are drawn as their outline, in one
 *  color; the normal and scaled sprites (a HUD for instance) are drawn as they are
 *  @param enabled true: wireframe, false: normal drawing
 *  @remarks From the next frame (applied when the commands of a frame are copied into the VRAM)
 */
static  __jo_force_inline void      jo_3d_set_wireframe(const bool enabled)
{
    __jo_vdp1_wireframe = enabled;
}

/** @brief Check the wireframe mode (see jo_3d_set_wireframe())
 *  @return true: wireframe
 */
static  __jo_force_inline bool      jo_3d_is_wireframe(void)
{
    return (__jo_vdp1_wireframe);
}

/** @brief Set a depth added to the polygons and sprites drawn after this call, to sort them (the farthest are drawn first)
 *  @param bias Depth (units). For instance, in a first person game the world is drawn with a positive bias and
 *  the weapon without bias: the weapon is always over the world, even when a wall is nearer than the weapon
 *  @remarks The depth used to sort is limited to 0 to 65535: the depth plus the bias must stay in this range
 *  @remarks The bias isn't reset at the end of the frame
 */
static  __jo_force_inline void      jo_3d_set_depth_bias(const int bias)
{
    __jo_vdp1_depth_bias = bias;
}

/** @brief Get the depth added to the polygons and sprites (see jo_3d_set_depth_bias())
 *  @return Depth (units)
 */
static  __jo_force_inline int       jo_3d_get_depth_bias(void)
{
    return (__jo_vdp1_depth_bias);
}


/** @brief Transform a point by the current matrix (for instance a world position into the view space, after
 *  jo_3d_camera_look_at() or the rotations and translations of the camera)
 *  @param in Point
 *  @param out Transformed point (output)
 */
void                                jo_3d_transform_point(const jo_pos3D_fixed * const in, jo_pos3D_fixed *out);

/** @brief Transform a point by a matrix (see jo_3d_transform_point(): the same result with the current matrix)
 *  @param m Matrix: 4 rows of 3 (the 3 axes, then the translation), for instance the matrix of a bone (see jo_3d_bone_callback)
 *  @param in Point
 *  @param out Transformed point (output)
 */
void                                jo_3d_transform_point_by(const jo_fixed (* const m)[3], const jo_pos3D_fixed * const in,
                                                             jo_pos3D_fixed * const out);

/** @brief Where a point is seen on the screen: a name over a character, a sight, an arrow toward a goal, a flare of the sun
 *  @param point Point, by the current matrix (a point of the world after jo_3d_camera_look_at())
 *  @param place Output: x and y in pixels from the center of the window, as jo_sprite_draw3D(), and z its depth (Q16.16)
 *  @return false if it is nearer than what is drawn, or behind the camera: x and y then only tell the side where it is (an arrow)
 *  @remarks It can be out of the screen: compare x and y with half of its size. It can be hidden by a wall
 *  @remarks Nothing overflows: far on a side, x and y stop at the end of jo_fixed
 */
bool                                jo_3d_point_to_screen(const jo_pos3D_fixed * const point, jo_pos3D_fixed * const place);

/** @brief The same for a point of the view space, already transformed (jo_3d_transform_point(), jo_3d_slave_transform_point(),
 *  jo_3d_world_to_view()). By any CPU
 *  @param view Point in the view (x right, y down, z forward)
 *  @param place Output, see jo_3d_point_to_screen(). It can be view itself
 *  @return See jo_3d_point_to_screen()
 */
bool                                jo_3d_view_to_screen(const jo_pos3D_fixed * const view, jo_pos3D_fixed * const place);

/** @brief Select the window of the next drawings of the slave CPU (call it on the slave CPU; jo_3d_slave_begin() selects
 *  the window of the master CPU, see jo_3d_select_window())
 *  @param window JO_3D_NEAR_WINDOW, JO_3D_FAR_WINDOW, JO_3D_FAR_WINDOW_2 or JO_3D_LAYER_WINDOW
 */
void                                jo_3d_slave_select_window(const int window);

/** @brief Copy the current matrix
 *  @param m Output: 12 values, 4 rows of 3 values. Rows 0 to 2: the rotation (m[2], m[5], m[8] is the direction of the
 *  view in the world when the matrix only has the rotations of the camera), row 3: the translation
 */
void                                jo_3d_get_matrix(jo_fixed *m);

/** @brief Multiply the current matrix by a reflection through a plane (a mirror: the camera matrix of the reflected view)
 *  @param normal Normal of the plane (unit vector, world space)
 *  @param distance The plane is n.p = distance (world units, Q16.16)
 *  @remarks The winding of the polygons is reversed in the reflected view: see jo_3d_set_mirror()
 */
void                                jo_3d_reflect_matrix(const jo_pos3D_fixed * const normal, const jo_fixed distance);

/** @brief Place an object by its axes: the current matrix multiplied by the matrix whose rows are the axes of the object
 *  and its position (a ship on a banked track, a vehicle on a slope: no angles to compute)
 *  @param position Position of the object (units of the current matrix, Q16.16)
 *  @param x_axis Its X axis (its right, unit vector)
 *  @param y_axis Its Y axis (its down: the Saturn Y goes down, unit vector)
 *  @param z_axis Its Z axis (its forward, unit vector)
 *  @remarks The 3 axes at right angles: other axes stretch or skew the object (its normals then light it wrong)
 */
void                                jo_3d_place_matrix(const jo_pos3D_fixed * const position, const jo_pos3D_fixed * const x_axis,
                                                       const jo_pos3D_fixed * const y_axis, const jo_pos3D_fixed * const z_axis);

/** @brief The next polygons of the master CPU are seen in a mirror: their front faces are counterclockwise on the screen
 *  @param mirror true in a reflected view (see jo_3d_reflect_matrix()), false after it
 */
void                                jo_3d_set_mirror(const bool mirror);

/** @brief Start the view reflected in a floor (polished stone, wet ground, calm water): the objects drawn until
 *  jo_3d_floor_reflection_end() are seen upside down under it. Draw the floor after it, see-through (screen doors,
 *  jo_3d_set_mesh_screen_doors()) or half transparent
 *  @param floor_y Height of the floor (world, Q16.16)
 *  @param depth_bias Depth bias of the reflection: behind the scene (positive: farther, see jo_3d_set_depth_bias())
 *  @remarks The current matrix is pushed (jo_3d_push_matrix()), reflected (jo_3d_reflect_matrix()) and the view is a mirror
 *  (jo_3d_set_mirror())
 */
void                                jo_3d_floor_reflection_begin(const jo_fixed floor_y, const int depth_bias);

/** @brief End the view started by jo_3d_floor_reflection_begin(): the matrix and the depth bias of before */
void                                jo_3d_floor_reflection_end(void);

/** @brief Get the projection distance (distance of the projection plane, in pixels)
 *  @return Q16.16 distance: a point of the view space (x, y, z) is drawn at (x * distance / z, y * distance / z)
 *  @remarks See jo_3d_perspective_angle()
 */
static  __jo_force_inline jo_fixed  jo_3d_get_projection_distance(void)
{
    return (__jo_vdp1_projection_distance);
}

/** @brief A camera looking nearly straight up or down: the horizon computed for this horizontal share of its direction at
 *  least (see jo_3d_get_horizon_y()) */
# define JO_3D_HORIZON_LEAST                (JO_FIXED_1 / 8)

/** @brief The row of the screen where a camera sees the horizon (a sky of the VDP2 that follows the camera: its horizon
 *  drawn on this row; its scroll from the heading: jo_atan2_fixed(forward->x, forward->z))
 *  @param forward Direction of the camera in the world (unit vector, Saturn Y: down)
 *  @return Row of the screen: below the middle when the camera looks up (out of the screen when it looks far up or down)
 */
static  __jo_force_inline int       jo_3d_get_horizon_y(const jo_vector_fixed * const forward)
{
    jo_fixed                        flat;

    flat = jo_fixed_sqrt(jo_fixed_mult(forward->x, forward->x) + jo_fixed_mult(forward->z, forward->z));
    return (JO_DIV_BY_2(jo_core_get_screen_height()) -
            jo_fixed2int(jo_fixed_mult(jo_3d_get_projection_distance(), jo_fixed_div(forward->y, JO_MAX(flat, JO_3D_HORIZON_LEAST)))));
}

/** @brief A point of the view of a first person camera in the world: the muzzle of the weapon held, a lamp in the hand, the
 *  direction through the crosshair (see jo_3d_world_to_view())
 *  @param eye Position of the camera (world), JO_NULL: a direction (turned only)
 *  @param yaw Turn of the camera to the left or the right (degrees: 0 looks along +Z, a positive yaw turns +Z toward +X)
 *  @param pitch Turn up or down (degrees: a positive pitch looks down, +Z toward +Y)
 *  @param view Point of the view (x right, y down, z forward, Q16.16)
 *  @param world The point in the world (output)
 *  @remarks The camera turned by the pitch then by the yaw (jo_3d_rotate_matrix_y(-yaw) then jo_3d_rotate_matrix_x(-pitch)
 *  for its matrix)
 */
void                                jo_3d_view_to_world(const jo_pos3D_fixed * const eye, const int yaw, const int pitch,
                                                        const jo_pos3D_fixed * const view, jo_pos3D_fixed * const world);

/** @brief A point of the world in the view of a first person camera (the inverse of jo_3d_view_to_world()): where a target
 *  is seen, the turn of the weapon toward it
 *  @param eye Position of the camera (world), JO_NULL: a direction (turned only)
 *  @param yaw Turn of the camera (degrees, see jo_3d_view_to_world())
 *  @param pitch Turn up or down (degrees)
 *  @param world Point of the world (Q16.16)
 *  @param view The point in the view (output: x right, y down, z forward)
 */
void                                jo_3d_world_to_view(const jo_pos3D_fixed * const eye, const int yaw, const int pitch,
                                                        const jo_pos3D_fixed * const world, jo_pos3D_fixed * const view);

/** @brief Check if a sphere (in the view space) can be seen (view frustum of the screen)
 *  @param center Center of the sphere in the view space (see jo_3d_transform_point())
 *  @param radius Radius (Q16.16)
 *  @param max_distance Farthest distance (Q16.16)
 *  @return true if a part of the sphere may be in the view (the test is conservative)
 */
bool                                jo_3d_is_sphere_visible(const jo_pos3D_fixed * const center, const jo_fixed radius, const jo_fixed max_distance);

/** @brief jo_3d_is_sphere_visible() for the slave CPU: with the rectangle of jo_3d_set_view_rect() as it was at
 *  jo_3d_slave_begin() (the master CPU can change it while the slave CPU draws)
 *  @param center Center of the sphere in the view space (see jo_3d_slave_transform_point())
 *  @param radius Radius (Q16.16)
 *  @param max_distance Farthest distance (Q16.16)
 *  @return true if a part of the sphere may be in the view (the test is conservative)
 */
bool                                jo_3d_slave_is_sphere_visible(const jo_pos3D_fixed * const center, const jo_fixed radius, const jo_fixed max_distance);

/** @brief Check if the bounding sphere of an object (in its own space) can be seen with the current matrix in the current
 *  window: in front of the near plane, nearer than the depth limit of the window (see jo_3d_set_depth_limit()) and in the
 *  view of its screen around the center of its projection
 *  @param center Center of the sphere (the space of the object: the current matrix transforms it)
 *  @param radius Radius (Q16.16, the space of the object: scaled by the largest stretch of the matrix), 0 or less: always seen
 *  @return true if a part of the sphere may be in the view (the test is conservative)
 *  @remarks The center transformed, a few products: much less than the vertices of a model. jo_3d_model_draw() calls it (see
 *           jo_3d_set_model_culling())
 *  @remarks The rectangle of jo_3d_set_view_rect() is not used (see jo_3d_is_sphere_visible())
 */
bool                                jo_3d_is_bounding_sphere_seen(const jo_pos3D_fixed * const center, const jo_fixed radius);

/** @brief jo_3d_is_bounding_sphere_seen() for the slave CPU: its matrix, its window, its projection (see jo_3d_slave_begin()) */
bool                                jo_3d_slave_is_bounding_sphere_seen(const jo_pos3D_fixed * const center, const jo_fixed radius);

/** @brief Smallest size on the screen of the objects tested by jo_3d_is_bounding_sphere_seen(), jo_3d_is_bounding_box_seen(),
 *  jo_3d_is_sphere_visible() (and their versions for the slave CPU), so of the models drawn by jo_3d_model_draw(): a smaller
 *  object (far away) is not drawn
 *  @param pixels Size (Q16.16 pixels: the diameter of the sphere, the longest side of the box on the screen), 0: none
 *  @remarks JO_FIXED_1 by default: the objects smaller than a pixel. The objects that must stay seen as a dot (lights far
 *           away) are drawn without the test, or with the size set to 0 for them
 *  @remarks Tested last (after the sides of the view): only the objects on the screen pay for it, a few products
 */
void                                jo_3d_set_min_screen_size(const jo_fixed pixels);

/** @brief Check if the oriented bounding box of an object (in its own space) can be seen with the current matrix in the
 *  current window: the same planes as jo_3d_is_bounding_sphere_seen(), but tighter for the long or flat objects
 *  @param center Center of the box (the space of the object: the current matrix transforms it)
 *  @param half_size Half sizes on x, y and z (Q16.16, the space of the object), one below 0: always seen
 *  @return true if a part of the box may be in the view (the test is conservative)
 *  @remarks About 20 products more than jo_3d_is_bounding_sphere_seen(): still much less than the vertices of a model
 *  @remarks jo_3d_mesh_get_bounding_box() gives the box of a mesh
 */
bool                                jo_3d_is_bounding_box_seen(const jo_pos3D_fixed * const center, const jo_pos3D_fixed * const half_size);

/** @brief jo_3d_is_bounding_box_seen() for the slave CPU: its matrix, its window, its projection (see jo_3d_slave_begin()) */
bool                                jo_3d_slave_is_bounding_box_seen(const jo_pos3D_fixed * const center, const jo_pos3D_fixed * const half_size);

/** @brief A rectangle of the screen (pixels, the edges are in it) */
typedef struct
{
    short                           left;
    short                           top;
    short                           right;
    short                           bottom;
}                                   jo_3d_rect;

/** @brief The objects are seen only in a rectangle of the screen: jo_3d_is_sphere_visible() is false for the spheres
 *  outside of it (the camera is in a building: the outside is seen only through its door, see jo_cells_outside_view())
 *  @param rect Rectangle (left > right: nothing is seen, but the spheres around the camera), JO_NULL: the whole screen
 *  @remarks Used by both CPUs: set it before jo_core_exec_on_slave()
 */
void                                jo_3d_set_view_rect(const jo_3d_rect * const rect);

/** @brief The rectangle of jo_3d_set_view_rect()
 *  @param rect The rectangle (output)
 *  @return false if there is none (the whole screen)
 */
bool                                jo_3d_get_view_rect(jo_3d_rect * const rect);

/** @brief Bounding sphere of the points of a mesh (the sphere around their bounding box)
 *  @param mesh Mesh
 *  @param center Center of the sphere (output, in the space of the mesh, whole units)
 *  @return Radius (whole units: 2 more than the half diagonal of the box, the points are rounded to whole units)
 *  @remarks Computed once (when the mesh is loaded), then used with jo_3d_is_sphere_visible() to skip the meshes outside
 *  of the view
 */
int                                 jo_3d_mesh_get_bounding_sphere(const jo_3d_mesh * const mesh, jo_pos3D_fixed * const center);

/** @brief Bounding box of the points of a mesh
 *  @param mesh Mesh
 *  @param center Center of the box (output, in the space of the mesh)
 *  @param half_size Half sizes on x, y and z (output, one more than the points: they are rounded to whole units)
 *  @remarks Computed once (when the mesh is loaded), then used with jo_3d_is_bounding_box_seen()
 */
void                                jo_3d_mesh_get_bounding_box(const jo_3d_mesh * const mesh, jo_pos3D_fixed * const center,
                                                                jo_pos3D_fixed * const half_size);

/** @brief Plane of a polygon for the rays (see jo_3d_mesh_create_ray_planes()): the normal and its distance, without the
 *  vertices (the models are in the slow work RAM) */
typedef struct
{
    short               nx;             // Normal (Q14)
    short               ny;
    short               nz;
    short               unused;
    int                 d;              // n.a (a: the first vertex, whole units)
    short               box[6];         // Box of the polygon (whole units, a margin of 1): x, y, z min, then max
}                       jo_3d_ray_plane;

/** @brief First polygon of a mesh hit by a ray (the bullets: the walls of a building, the rooms of a level...)
 *  @param mesh Mesh
 *  @param origin Origin (in the space of the mesh)
 *  @param dir Direction (unit vector, in the space of the mesh)
 *  @param best Distance of the nearest hit (Q16.16): give the length of the ray, updated when a nearer polygon is hit
 *  @param normal Normal of the polygon hit (in the space of the mesh): updated
 *  @return true if a nearer polygon was hit
 *  @remarks Only the front faces are hit. 32 bits integers (whole units, polygons up to 4000 units): the 64 bits
 *  operations are slow on the SH-2
 */
bool                                jo_3d_mesh_ray_hit(const jo_3d_mesh * const mesh, const jo_pos3D_fixed * const origin,
                                                       const jo_pos3D_fixed * const dir, jo_fixed * const best,
                                                       jo_pos3D_fixed * const normal);

/** @brief Check if a ray hits a box (a pillar, a crate, a wall as a box: a shadow for jo_3d_point_lights_set_occlusion(),
 *  a halo hidden for jo_3d_glows_set_occlusion(), a line of sight), far cheaper than the polygons of a mesh
 *  @param origin Origin (world, Q16.16)
 *  @param dir Direction (unit vector)
 *  @param max_t Length of the ray (Q16.16)
 *  @param center Center of the box (world, Q16.16), its sides along the axes
 *  @param half_size Half of its sizes (Q16.16)
 *  @return true if the ray goes through the inside of the box (a ray along a face doesn't hit)
 *  @remarks No division for an axis where the ray stays between the 2 faces of the box (a pillar from the floor to the
 *  ceiling) or where it stays out
 */
bool                                jo_3d_ray_box_hit(const jo_pos3D_fixed * const origin, const jo_pos3D_fixed * const dir, const jo_fixed max_t,
                                                      const jo_pos3D_fixed * const center, const jo_pos3D_fixed * const half_size);

/** @brief Keep a point out of a box (a walker and a pillar, a crate, a wall as a box): a point in the box goes to its nearest
 *  side on X or on Z, its height unchanged
 *  @param position The point (world, Q16.16), moved if it is in the box
 *  @param center Center of the box (world, Q16.16), its sides along the axes
 *  @param half_size Half of its sizes (Q16.16), with the radius of the walker added on X and on Z
 *  @return true if the point was in the box
 */
bool                                jo_3d_push_out_of_box(jo_pos3D_fixed * const position, const jo_pos3D_fixed * const center,
                                                          const jo_pos3D_fixed * const half_size);

/** @brief The planes of the polygons of a mesh for jo_3d_mesh_ray_hit_with_planes() (the rays are faster: the most polygons are
 *  rejected by their plane)
 *  @param mesh Mesh (its polygons don't change)
 *  @return The planes (jo_free() them before the mesh), JO_NULL if the memory is full
 */
jo_3d_ray_plane                     *jo_3d_mesh_create_ray_planes(const jo_3d_mesh * const mesh);

/** @brief jo_3d_mesh_ray_hit() with the planes of the polygons of the mesh (the same result, faster)
 *  @param mesh Mesh
 *  @param planes The planes of the mesh (see jo_3d_mesh_create_ray_planes()), JO_NULL: without them
 *  @param origin Origin (in the space of the mesh)
 *  @param dir Direction (unit vector, in the space of the mesh)
 *  @param best Distance of the nearest hit (Q16.16): give the length of the ray, updated when a nearer polygon is hit
 *  @param normal Normal of the polygon hit (in the space of the mesh): updated
 *  @return true if a nearer polygon was hit
 */
bool                                jo_3d_mesh_ray_hit_with_planes(const jo_3d_mesh * const mesh, const jo_3d_ray_plane * const planes,
                                                                   const jo_pos3D_fixed * const origin, const jo_pos3D_fixed * const dir,
                                                                   jo_fixed * const best, jo_pos3D_fixed * const normal);

/** @brief Draw a sprite standing on the ground and facing the camera (trees, grass, characters far away...)
 *  @param sprite_id Sprite Id returned by jo_sprite_add(), jo_sprite_add_tga(), jo_sprite_add_bin(), etc
 *  @param foot Position of the bottom center of the sprite (world space, Q16.16)
 *  @param width Width (world units, Q16.16)
 *  @param height Height (world units, Q16.16)
 *  @param sway Horizontal offset of the top of the sprite (world units, Q16.16): wind
 *  @param flip Horizontal flip
 *  @return true if it is drawn (false: behind the camera, outside of the screen or too near)
 *  @remarks The sprite is sorted with the depth of its foot (see jo_3d_set_depth_bias())
 */
bool                                jo_3d_draw_standing_sprite(const int sprite_id, const jo_pos3D_fixed * const foot, const jo_fixed width,
                                                               const jo_fixed height, const jo_fixed sway, const bool flip);

/*
** Fade of the far standing sprites: they appear little by little instead of all at once (the trees at the end of the view).
** Their pixels are mixed with the screens of the VDP2 under them (the sky) by the color calculation of the sprites: each
** pixel once, at the display (a half transparent polygon of the VDP1 can't be mixed with the VDP2, and its pixels drawn
** twice by the lines of a quad were mixed twice). A sprite that fades is drawn with its 16 colors in a bank of the color
** RAM: the color calculation bits of the palette pixels (sprite type 3: bits 12 and 11) choose one of the 4 ratios of the
** sprites, the bits 0 (near: opaque) to JO_3D_FADE_LEVELS (far: the most transparent).
** The VDP2: jo_vdp2_set_blend_mode(JO_VDP2_BLEND_RATIO); jo_vdp2_enable_blend(JO_SPRITE_SCREEN, 0);
** jo_vdp2_set_sprite_blend_ratios(0, 8, 16, 24) (ratio 0: the other sprites stay opaque)
*/

/** @brief Levels of the fade (the color calculation ratios 1 to 3 of the sprites, see jo_vdp2_set_sprite_blend_ratios()) */
# define JO_3D_FADE_LEVELS                  (3)
/** @brief Levels of the fine fade (the ratios 1 to 7: bits 13 to 11, see jo_3d_set_fade_levels()) */
# define JO_3D_FADE_FINE_LEVELS             (7)
/** @brief Bit of the level in the color code of a sprite (sprite type 3: its color calculation bits 12 and 11) */
# define JO_3D_FADE_LEVEL_SHIFT             (11)
/** @brief The bits of the level in the color code of a sprite (the fine fade: bits 13 to 11) */
# define JO_3D_FADE_LEVEL_MASK              (JO_3D_FADE_FINE_LEVELS << JO_3D_FADE_LEVEL_SHIFT)

/** @brief A standing sprite that fades with the distance (see jo_3d_set_fade_distances()): its 16 colors copied in a bank of
 *  a palette, used beyond the start of the fade
 *  @param sprite_id A 16 colors texture with its color lookup table (jo_sprite_add_image_4bits_lut()); its smaller copies too
 *  @param palette Palette of the bank (jo_create_palette()); JO_NULL: the sprite no longer fades
 *  @param bank Bank of 16 colors in the palette: 1 to 15 (its colors bank * 16 + 1 to bank * 16 + 15 of the palette)
 *  @return false if the sprite is not a 16 colors texture with its table, or if 16 sprites already fade
 *  @remarks Freed sprites are forgotten (jo_sprite_free_from()). A palette pixel is not shaded (gouraud) by the VDP1
 *  @remarks The color calculation mode is the same for all the screens: not with the additive sprites
 *  (jo_enable_additive_sprites()) or the glows (jo/glow.h) at the same time, stop the fade then (jo_3d_set_fade_distances(0, 0))
 *  @remarks Not in the 640 and 704 pixels modes
 */
bool                                jo_3d_set_sprite_fade(const int sprite_id, const jo_palette * const palette, const int bank);

/** @brief The distances of the fade of the standing sprites (see jo_3d_set_sprite_fade()): opaque up to start, then
 *  JO_3D_FADE_LEVELS levels more and more transparent up to end (beyond: the most transparent; don't draw them)
 *  @param start Depth of the start (world units, Q16.16)
 *  @param end Depth of the end (world units, Q16.16); end <= start: no fade (the default)
 *  @remarks The slave CPU takes them at jo_3d_slave_begin() (see jo_3d_slave_set_fade_distances())
 */
void                                jo_3d_set_fade_distances(const jo_fixed start, const jo_fixed end);

/** @brief The level of the fade of the polygons of a mesh drawn in the colors of a palette (16 colors textures drawn in a bank:
 *  jo_3d_set_mesh_polygon_texture_bank(), the models loaded with jo_3d_set_model_palette(); the palette colors without
 *  texture): a whole object far away mixed with the screens of the VDP2 under it (the sky, the ground), as the standing
 *  sprites (see jo_3d_set_sprite_fade()). The VDP2 mixes each pixel once: no time of the VDP1 nor of the CPU
 *  @param mesh Mesh
 *  @param level 0 (opaque) to jo_3d_get_fade_levels() (the most transparent)
 *  @remarks The RGB polygons and the textures with their color lookup table stay opaque (ratio 0). A palette pixel is not
 *  shaded by the gouraud of the VDP1: no gouraud on these polygons. Their color codes below 2048 (the palettes 0 to 7): the
 *  bits 11 to 13 are the level. The VDP2 as for the standing sprites (see jo_3d_set_sprite_fade())
 *  @remarks A scene fades its far instances itself: jo_3d_scene_set_fade()
 */
void                                jo_3d_set_mesh_fade_level(jo_3d_mesh * const mesh, const int level);

/** @brief The levels of the fade of the sprites: JO_3D_FADE_LEVELS (default) or JO_3D_FADE_FINE_LEVELS (smoother steps: the
 *  VDP2 in its fine blend, jo_vdp2_set_sprite_fine_blend(true), and the ratios 1 to 7 set with jo_vdp2_set_sprite_blend_ratio())
 *  @param levels JO_3D_FADE_LEVELS or JO_3D_FADE_FINE_LEVELS
 *  @remarks Before jo_3d_set_fade_distances()
 */
void                                jo_3d_set_fade_levels(const int levels);

/** @brief The levels of the fade (see jo_3d_set_fade_levels()) */
int                                 jo_3d_get_fade_levels(void);

/** @brief Create an empty mesh made of shared points and polygons (indexes of the points)
 *  @param point_count Point count
 *  @param polygon_count Polygon count
 *  @return The mesh (points, polygons and attributes cleared) or JO_NULL if out of memory
 *  @remarks Set the points, the vertices of the polygons and their attributes (see jo_3d_set_mesh_polygon_texture()).
 *  Free the mesh with jo_3d_free_mesh()
 */
jo_3d_mesh                          *jo_3d_create_indexed_mesh(const unsigned int point_count, const unsigned int polygon_count);

/** @brief Draw the polygons that use a texture in parts when they are near the camera (2 x 2 or 4 x 4 parts, each part
 *  with its tile of the texture)
 *  @param sprite_id Texture (RGB, 256 colors or 16 colors sprite, width multiple of 16: 2 x 2 tiles, of 32: 4 x 4 tiles
 *  too; a 256 colors tile is drawn with the bank of the polygon: its palette)
 *  @return true if the tiles were created
 *  @remarks The VDP1 maps a texture without perspective: a big polygon near the camera (a wall, the ground) is distorted,
 *  and the parts of a polygon clipped by the near plane get the whole texture. In parts, each part keeps its piece of the
 *  texture, the distortion stays small and the parts are sorted with their own depth (fewer sorting errors near the camera).
 *  A polygon is drawn in parts when its farthest vertex is 1.5 times (2 x 2) or 3 times (4 x 4) farther than its nearest
 *  vertex, or when it crosses the near plane
 *  @remarks The tiles are new sprites (copies of the texture: about twice the VRAM of the texture). Call it once, after the
 *  texture was added (jo_sprite_add(), jo_sprite_add_bin(), etc)
 *  @remarks Without this call, the engine makes the tiles of a texture (and its finer tiles, see
 *  jo_3d_set_texture_subdivision_fine()) the first time one of its polygons needs them, in a cache in the free VRAM after
 *  the sprites (given back when a sprite needs the room; the tiles not drawn for a while are replaced by the next ones): the
 *  polygons are drawn in parts from the next frame. The call keeps the tiles for good (no frame without them, no time to
 *  make them while the game runs)
 *  @remarks A texture magnified near the camera (a few texels on a big quad): see jo_3d_set_texture_subdivision_fine()
 */
bool                                jo_3d_set_texture_subdivision(const int sprite_id);

/** @brief Add finer tiles to the tiles of a texture (see jo_3d_set_texture_subdivision()): 8 x 8 and 16 x 16 tiles, for the parts
 *  of its polygons cut in 4 x 4 parts that cross the near plane, go very far outside of the screen, are big and partly out
 *  of the screen, or still distorted by the perspective. The last tile of a part through the near plane is drawn whole on what is seen of it (the VDP1 can't start a texture at any column):
 *  its texture is squeezed by up to a tile, 8 texels of a 32 x 32 texture with the 4 x 4 tiles, 2 with the 16 x 16 tiles.
 *  For a texture magnified near the camera (texels of more than about 10 pixels: a texture of a few texels on a big wall,
 *  a big floor)
 *  @param sprite_id Texture (RGB, 256 colors or 16 colors sprite, width and height multiples of 16)
 *  @return true if the tiles were created (with the 2 x 2 and 4 x 4 tiles if they were not)
 *  @remarks One more sprite, the tiles one under the other, 1/8 of the width of the texture and at least 8 pixels wide (16 for
 *  16 colors: a narrower tile has its texels repeated): 3 times the VRAM of the texture (64 pixels wide and more, RGB and
 *  256 colors; 128, 16 colors), 6 times for a 32 x 32 RGB texture. More parts near the camera (CPU time, VDP1 commands)
 */
bool                                jo_3d_set_texture_subdivision_fine(const int sprite_id);

/** @brief Draw the polygons of a texture without tiles in bands of its lines when they are spread in depth (on by default
 *  for the textures of the models and of jo_3d_set_mesh_polygon_texture(): the textures stretched in fans are gone)
 *  @param sprite_id Texture
 *  @param enabled true: in bands, false: as one polygon
 *  @remarks The VDP1 maps a texture without perspective: a polygon far deeper at one end than at the other (a road ahead, a
 *  floor, a wall seen along it) has its texture stretched in a fan. The lines of a texture one after the other in the VRAM, a
 *  band of its lines is a texture too: the polygon is drawn in 2 to 16 bands along its edges A-D and B-C (the lines of the
 *  texture), each one projected from its corners (the error of jo_3d_set_texture_subdivision_error() divided by their
 *  count), with no copy of the texture (no VRAM). Only where the depth changes more along the edges A-D and B-C than along
 *  the lines (from A to B); a polygon that crosses the near plane, when its lines are nearly parallel to it (each band cut
 *  along its lines). The other way: jo_3d_set_texture_bands_turned()
 *  @remarks The height of the texture is cut in bands whose first line starts at a multiple of 8 bytes in the VRAM
 */
void                                jo_3d_set_texture_bands(const int sprite_id, const bool enabled);

/** @brief Draw the polygons of a texture in bands both ways (see jo_3d_set_texture_bands()): a copy of the texture turned by
 *  90 degrees, whose lines are the columns of the texture, for the polygons whose depth changes more along the lines of the
 *  texture (a ground seen across its texture, a wall seen along it)
 *  @param sprite_id Texture (RGB, 256 colors or 16 colors sprite; its height a multiple of 8 pixels, 16 for 16 colors)
 *  @return true if the copy exists
 *  @remarks One more sprite, as much VRAM as the texture: for the big polygons seen from any side (the ground, the roads,
 *  the floors). Load the textures used everywhere first: the VRAM taken by the copies is not there for the next textures
 */
bool                                jo_3d_set_texture_bands_turned(const int sprite_id);

/** @brief Draw the polygons of a texture that repeats as a grid of cells, the whole texture on each one
 *  @param sprite_id Texture (for its tiles: RGB, 256 colors or 16 colors sprite, width multiple of 16, of 32 for the 4 x 4
 *  tiles, see jo_3d_set_texture_subdivision())
 *  @param cell Size of the texture in the world (units): a polygon is cut in about its sides / cell cells on each side (1 to
 *  16), 0: as one polygon (the default)
 *  @remarks The VDP1 maps a texture without perspective: on small cells it doesn't fan out and nothing is clipped. Only the
 *  4 corners of a polygon are transformed, the points of its grid are placed between them in the view space and projected
 *  (about 80 cycles a point), the cells written straight in the command table (about 110 cycles a cell). The cells out of the
 *  screen or behind the camera are skipped; the rows of cells near the camera cut in 2 x 2 or 4 x 4 parts with the tiles of
 *  the texture (4 x 4 through the near plane), the parts through the near plane clipped, the big parts partly out of the
 *  screen cut where they leave it (a few thousand cycles each: the VDP1 would spend its time out of the screen); the smaller
 *  copies of the texture (jo_3d_set_texture_mipmaps()) chosen row by row, half as many cells on a side far away. A shaded
 *  polygon (gouraud table with 4 different colors) gets the gouraud colors of each cell (slower)
 *  @remarks A floor, a wall, a road made of big quads (fewer points and polygons in the model, less memory and CPU for
 *  the transformation), the texture repeated: a quad of 8 x 4 m with a texture of 2 m: 4 x 2 cells. A quad made for a
 *  texture drawn once (most models) keeps cell 0. Not the triangles. jo_model.py --grid cuts the quads of a model whose
 *  texture repeats (UV beyond 0 to 1) in quads of one texture each
 *  @remarks The tiles are new sprites (about twice the VRAM of the texture), made once by this function
 */
void                                jo_3d_set_texture_grid(const int sprite_id, const int cell);

/** @brief Like jo_3d_set_texture_subdivision(), but the parts of a polygon cut for the perspective of its texture keep the sort
 *  key of the whole polygon: for a model whose polygons are already in the right order (made of small quads, a lamp against a
 *  ceiling); the polygons that cross the near plane, or are big and mostly out of the screen, are sorted by parts
 *  @param sprite_id Texture (see jo_3d_set_texture_subdivision())
 *  @return true if the tiles were created
 *  @remarks The texture is corrected as with jo_3d_set_texture_subdivision(). Big polygons that other objects stand on or
 *  against: jo_3d_set_texture_subdivision() (each part with its own depth)
 */
bool                                jo_3d_set_texture_subdivision_near_only(const int sprite_id);

/** @brief Draw in parts (see jo_3d_set_texture_subdivision()) only the polygons of a texture whose nearest vertex is nearer
 *  than a depth: the ground next to the camera, where its texture slides the most (farther, the parts cost CPU time for
 *  little)
 *  @param sprite_id Texture (see jo_3d_set_texture_subdivision())
 *  @param depth Depth in the view space (fixed), 0: all the polygons (default)
 */
void                                jo_3d_set_texture_subdivision_depth(const int sprite_id, const jo_fixed depth);

/** @brief Distortion of a texture over which its polygons are drawn in parts (see jo_3d_set_texture_subdivision()): a
 *  pattern with straight lines (a tiled floor) shows the distortion more, the lines bend where a part meets a whole polygon
 *  @param sprite_id Texture (see jo_3d_set_texture_subdivision())
 *  @param pixels Distortion (pixels on the screen, 1 to 255), 0: the default (4 pixels, up to 8 by itself when the CPUs
 *  have little time left, up to 12 when the frame is late: the texture glides, it never jumps). A value set here doesn't change with the load
 */
void                                jo_3d_set_texture_subdivision_error(const int sprite_id, const int pixels);

/** @brief Draw the polygons in parts only where it is needed to draw them at all (see jo_3d_set_texture_subdivision()): the
 *  polygons that cross the near plane, and those beyond the guard band in 2 x 2 parts only (see jo_3d_set_guard_band(); a
 *  bigger guard band keeps them few); not for the perspective of their texture, nor the big ones mostly out of the screen
 *  (the VDP1 draws their pixels out of the screen too)
 *  @param enabled true: fewer parts (the CPU time of the parts saved), false: the default
 *  @remarks For both CPUs. A split screen (2 views per frame, each one half as high: the texture slides less, the VDP1 has
 *  time to spare): about 10 % of the time of the CPUs (Mednafen emulated a split screen of a 3D game 10 % faster)
 */
void                                jo_3d_set_fewer_parts(const bool enabled);

/** @brief Create smaller copies of a texture (half and quarter size, "mipmaps") used when the texture is drawn small
 *  @param sprite_id Texture (RGB sprite, width multiple of 16: half size, of 32: quarter size too)
 *  @return true if the copies were created
 *  @remarks The VDP1 reads all the texels of a texture, even when it is drawn small: a polygon far away costs as much as
 *  its texture. The smallest copy that has at least as many texels as pixels on the screen is used: the polygons and the
 *  standing sprites (jo_3d_draw_standing_sprite()) far away cost less VDP1 time, and their texture flickers less
 *  @remarks The copies are new sprites (a third of the VRAM of the texture). Call it once, after the texture was added
 *  @remarks A polygon with the texture seen as a thin line of the screen (the ground at a grazing angle, 64 pixels long at
 *  least and 4 pixels wide at most) is drawn as a polygon of the mean color of the texture, as thin as it: the VDP1 drew
 *  its lines along the whole polygon (about the square of its length in pixels, 10 to 20 % of a frame on a hilly ground)
 */
bool                                jo_3d_set_texture_mipmaps(const int sprite_id);

/** @brief Give a texture its smaller copies made beforehand (see jo_3d_set_texture_mipmaps()): for the textures it can't
 *  reduce itself (256 colors: their palette is chosen per polygon), or reduced better by a tool (the averages in the colors
 *  of the palette, a mean color searched among 255 at the loading took seconds)
 *  @param sprite_id Texture
 *  @param half_id The copy of half size (width and height), added after the texture; the copy of quarter size: the sprite
 *  after it
 *  @param levels 1: the half size only, 2: the half and quarter sizes
 *  @return false if the copies are not of the color mode of the texture, not of its half and quarter sizes, or if it has
 *  copies already
 *  @remarks Drawn with the bank of the polygon (a 256 colors copy: its palette). A thin polygon far away is not drawn of
 *  the mean color of these textures (see jo_3d_set_texture_mipmaps(): no mean color is known)
 */
bool                                jo_3d_set_texture_mipmap_copies(const int sprite_id, const int half_id, const int levels);

#ifdef JO_COMPILE_WITH_DUAL_CPU_SUPPORT

/*
** 3D on the slave CPU: the slave CPU draws objects at the same time as the master CPU (for instance the ground on the
** slave CPU, the characters and the buildings on the master CPU). Sequence of a frame:
**   master CPU: camera matrix, jo_3d_slave_begin(), jo_core_exec_on_slave(my_slave_function), other drawings,
**               jo_core_wait_for_slave(), jo_3d_slave_end()
**   slave CPU (my_slave_function): jo_3d_slave_mesh_draw() for each object (jo_3d_slave_transform_point() to cull them)
** The slave CPU starts with the matrix of the camera given to jo_3d_slave_begin(), it has its own (small) matrix stack
*/

/** @brief Place a model as jo_3d_place_matrix(), made flat on the ground along the light: drawn there, it is its exact shadow
 *  @param position Position of the object (16.16)
 *  @param x_axis Its X axis
 *  @param y_axis Its Y axis
 *  @param z_axis Its Z axis
 *  @param light_x Move of the shadow for a height of 1 over the ground (0: the sun at the zenith), along X
 *  @param light_z The same along Z
 *  @param ground_y The Y of the ground (a horizontal plane)
 *  @remarks Between jo_3d_push_matrix() and jo_3d_pop_matrix(), with a model of jo_3d_model_make_shadow() and a depth bias that
 *  puts it behind the objects (jo_3d_set_depth_bias()). A shadow costs the same as the model: a model with fewer polygons
 */
void                                jo_3d_place_shadow_matrix(const jo_pos3D_fixed * const position, const jo_pos3D_fixed * const x_axis,
                                                              const jo_pos3D_fixed * const y_axis, const jo_pos3D_fixed * const z_axis,
                                                              const jo_fixed light_x, const jo_fixed light_z, const jo_fixed ground_y);

/** @brief Prepare the 3D drawing of the slave CPU (call it on the master CPU, before jo_core_exec_on_slave())
 *  @remarks The slave CPU uses a copy of the current matrix, the current depth bias and the current window
 *  @remarks A second drawing of the slave CPU in a frame (a split screen): after jo_core_wait_for_slave() of the first one
 *  (this function replaces the matrix and the counters that the slave CPU uses while it draws)
 */
void                                jo_3d_slave_begin(void);

/** @brief Reflect the current matrix of the slave CPU through a plane (call it on the slave CPU, see jo_3d_reflect_matrix()):
 *  the reflection of a floor or of a mirror drawn by the slave CPU while the master CPU does something else
 *  @param normal Normal of the plane (unit vector)
 *  @param distance Distance of the plane from the origin along its normal (Q16.16)
 */
void                                jo_3d_slave_reflect_matrix(const jo_pos3D_fixed * const normal, const jo_fixed distance);

/** @brief Place an object by its axes on the slave CPU (call it on the slave CPU, see jo_3d_place_matrix()) */
void                                jo_3d_slave_place_matrix(const jo_pos3D_fixed * const position, const jo_pos3D_fixed * const x_axis,
                                                             const jo_pos3D_fixed * const y_axis, const jo_pos3D_fixed * const z_axis);

/** @brief The objects drawn next by the slave CPU are in a reflected view (call it on the slave CPU, see jo_3d_set_mirror())
 *  @param mirror true in a reflected view (see jo_3d_slave_reflect_matrix()), false after it
 */
void                                jo_3d_slave_set_mirror(const bool mirror);

/** @brief Change the depth bias of the objects drawn by the slave CPU (call it on the slave CPU)
 *  @param bias Depth (see jo_3d_set_depth_bias())
 */
void                                jo_3d_slave_set_depth_bias(const int bias);

/** @brief Start the view reflected in a floor on the slave CPU (call it on the slave CPU, see jo_3d_floor_reflection_begin())
 *  @param floor_y Height of the floor (world, Q16.16)
 *  @param depth_bias Depth bias of the reflection
 */
void                                jo_3d_slave_floor_reflection_begin(const jo_fixed floor_y, const int depth_bias);

/** @brief End the view started by jo_3d_slave_floor_reflection_begin() (call it on the slave CPU) */
void                                jo_3d_slave_floor_reflection_end(void);

/** @brief Change the guard band of the objects drawn by the slave CPU (call it on the slave CPU, see jo_3d_set_guard_band())
 *  @param pixels Distance outside of the screen (0 to JO_3D_MAX_GUARD_BAND)
 *  @remarks jo_3d_slave_begin() copies the guard band of the master CPU: the change lasts until the next frame
 */
void                                jo_3d_slave_set_guard_band(const int pixels);

/** @brief Transform a point by the matrix of the slave CPU (call it on the slave CPU, see jo_3d_transform_point())
 *  @param in Point
 *  @param out Transformed point (output)
 */
void                                jo_3d_slave_transform_point(const jo_pos3D_fixed * const in, jo_pos3D_fixed *out);

/** @brief Push the matrix of the slave CPU (call it on the slave CPU, see jo_3d_push_matrix())
 *  @return false if the stack of the slave CPU is full (4 matrices)
 */
bool                                jo_3d_slave_push_matrix(void);

/** @brief Pop the matrix of the slave CPU (call it on the slave CPU, see jo_3d_pop_matrix()) */
void                                jo_3d_slave_pop_matrix(void);

/** @brief Translate the matrix of the slave CPU (call it on the slave CPU, see jo_3d_translate_matrix_fixed())
 *  @param x X (Q16.16)
 *  @param y Y (Q16.16)
 *  @param z Z (Q16.16)
 */
void                                jo_3d_slave_translate_matrix_fixed(const jo_fixed x, const jo_fixed y, const jo_fixed z);

/** @brief Rotate the matrix of the slave CPU (call it on the slave CPU, see jo_3d_rotate_matrix())
 *  @param x X angle (degrees)
 *  @param y Y angle (degrees)
 *  @param z Z angle (degrees)
 */
void                                jo_3d_slave_rotate_matrix(const int x, const int y, const int z);

/** @brief Rotate the matrix of the slave CPU around an axis by a precise angle (call it on the slave CPU): a slow turn
 *  (a big wheel, a fan) moves by less than a degree per frame
 *  @param axis JO_3D_AXIS_X, JO_3D_AXIS_Y or JO_3D_AXIS_Z
 *  @param angle Angle (jo_angle: 65536 = 360 degrees)
 */
void                                jo_3d_slave_rotate(const int axis, const jo_angle angle);

/** @brief Rotate the matrix of the slave CPU around any axis (call it on the slave CPU, see jo_3d_rotate_matrix_axis()) */
void                                jo_3d_slave_rotate_matrix_axis(const jo_pos3D_fixed * const axis, const jo_angle angle);

/** @brief Scale the matrix of the slave CPU (call it on the slave CPU, see jo_3d_set_scale_fixed())
 *  @param x X scale (Q16.16)
 *  @param y Y scale (Q16.16)
 *  @param z Z scale (Q16.16)
 */
void                                jo_3d_slave_set_scale_fixed(const jo_fixed x, const jo_fixed y, const jo_fixed z);

/** @brief Draw some ranges of polygons of a mesh on the slave CPU, without copying them (see jo_3d_mesh_draw_ranges())
 *  @param mesh Mesh
 *  @param point_count Number of points used by these polygons (JO_3D_SLAVE_MAX_VERTICES at most)
 *  @param ranges Ranges of polygons
 *  @param range_count Number of ranges
 *  @return false if the command table of the slave CPU is full (JO_3D_SLAVE_MAX_COMMANDS) or a polygon uses a point after
 *  point_count
 */
bool                                jo_3d_slave_mesh_draw_ranges(const jo_3d_mesh * const mesh, const unsigned int point_count,
                                                                 const jo_3d_polygon_range * const ranges, const int range_count);

/** @brief Draw some ranges of polygons of a mesh whose points are known too, on the slave CPU (see
 *  jo_3d_mesh_draw_points_ranges()) */
bool                                jo_3d_slave_mesh_draw_points_ranges(const jo_3d_mesh * const mesh, const jo_3d_polygon_range * const points,
                                                                        const int point_range_count,
                                                                        const jo_3d_polygon_range * const ranges, const int range_count);

/** @brief jo_3d_slave_mesh_draw_ranges() with the points of the ranges known (see __jo_3d_draw_ranges_from()) */
bool                                __jo_3d_slave_draw_ranges_from(const jo_3d_mesh * const mesh, const unsigned int first_point,
                                                                   const unsigned int point_count,
                                                                   const jo_3d_polygon_range * const ranges, const int range_count);

/** @brief Draw a mesh on the slave CPU (call it on the slave CPU, between jo_3d_slave_begin() and jo_3d_slave_end())
 *  @param mesh Mesh (JO_3D_SLAVE_MAX_VERTICES points at most, 1024 by default, see jo_engine_makefile)
 *  @return false if the command table of the slave CPU is full (JO_3D_SLAVE_MAX_COMMANDS, 960 by default)
 */
static  __jo_force_inline bool      jo_3d_slave_mesh_draw(const jo_3d_mesh * const mesh)
{
#ifdef JO_DEBUG
    if (mesh == JO_NULL)
    {
        jo_core_error("mesh is null");
        return (false);
    }
#endif
    return (jo_3d_slave_mesh_draw_ranges(mesh, mesh->data.point_count, JO_NULL, 0));
}

/** @brief VDP1 commands used by the slave CPU in the last frame (see jo_3d_slave_end())
 *  @return Command count (polygons and their parts)
 *  @remarks With jo_3d_slave_get_max_commands(): the room left for more objects on the slave CPU
 */
int                                 jo_3d_slave_get_command_count(void);

/** @brief Draw a sprite standing on the ground and facing the camera on the slave CPU (see jo_3d_draw_standing_sprite())
 *  @param sprite_id Sprite Id
 *  @param foot Position of the bottom center of the sprite (world space, Q16.16)
 *  @param width Width (world units, Q16.16)
 *  @param height Height (world units, Q16.16)
 *  @param sway Horizontal offset of the top of the sprite (world units, Q16.16): wind
 *  @param flip Horizontal flip
 *  @return true if it is drawn (false: behind the camera, outside of the screen, too near, or the commands of the slave CPU
 *  are used up)
 *  @remarks The sprite attributes are the ones of the master CPU at jo_3d_slave_begin(), the depth bias the one of the
 *  slave CPU (jo_3d_slave_set_depth_bias())
 */
bool                                jo_3d_slave_draw_standing_sprite(const int sprite_id, const jo_pos3D_fixed * const foot,
                                                                     const jo_fixed width, const jo_fixed height,
                                                                     const jo_fixed sway, const bool flip);

/** @brief The distances of the fade of the standing sprites of the slave CPU (see jo_3d_set_fade_distances()), until the
 *  next jo_3d_slave_begin() (call it on the slave CPU)
 *  @param start Depth of the start (world units, Q16.16)
 *  @param end Depth of the end (world units, Q16.16); end <= start: no fade
 */
void                                jo_3d_slave_set_fade_distances(const jo_fixed start, const jo_fixed end);

/** @brief Commands drawn by the slave CPU since jo_3d_slave_begin() (0 after jo_3d_slave_end())
 *  @return Command count
 *  @remarks Called by the master CPU while the slave CPU draws: the count at this moment
 */
int                                 jo_3d_slave_get_current_command_count(void);

/** @brief Commands the slave CPU can draw in a frame (the others are dropped, jo_3d_slave_mesh_draw() returns false)
 *  @return Command count
 */
int                                 jo_3d_slave_get_max_commands(void);

/** @brief Points of the biggest object the slave CPU can draw (a bigger object is not drawn)
 *  @return Point count
 */
int                                 jo_3d_slave_get_max_vertices(void);

/** @brief Add the polygons drawn by the slave CPU to the frame (call it on the master CPU, after jo_core_wait_for_slave())
 *  @remarks The commands kept for what is drawn after it are not used (see jo_3d_slave_set_kept_commands()): the last polygons
 *  of the slave CPU are dropped when there is no room left
 */
void                                jo_3d_slave_end(void);

/** @brief Start the drawing of meshes by the 2 CPUs: each jo_3d_shared_mesh_draw() until jo_3d_shared_end() is drawn by
 *  the master CPU or by the slave CPU
 *  @remarks The simple way to use the second CPU for many objects (the cars of a race, the enemies of a level, the pieces
 *  of a scene): the same calls as with jo_3d_mesh_draw(), no function for the slave CPU to write
 *  @remarks The slave CPU draws with the window, the light, the fog and the fade of the first jo_3d_shared_mesh_draw(): don't
 *  change them before jo_3d_shared_end() (the matrix and the depth bias are those of each call)
 *  @remarks Each CPU prepares once what comes from the window and from the settings, then a mesh costs only what depends on
 *  it: less time per object than jo_3d_mesh_draw(), which prepares them for each one (the gain counts for small objects).
 *  A mesh goes through the general way by itself when the CPU draws with a tint, an environment map, the parts of a
 *  skeleton, vertex indexes apart, the DSP, or when the fog or the light at the vertices is compiled
 *  @remarks Not between jo_3d_slave_begin() and jo_3d_slave_end(), no jo_core_exec_on_slave() before jo_3d_shared_end()
 *  (the drawing uses them)
 */
void                                jo_3d_shared_begin(void);

/** @brief Draw a mesh with the current matrix and the current depth bias, by the CPU that has the least work: given to the
 *  slave CPU (it starts at once, while the master CPU goes on with the game); when enough meshes wait for it, the master
 *  CPU takes the last ones back and draws them in a row, as by jo_3d_mesh_draw() (a few meshes drawn one after the other
 *  cost less than each one drawn between the matrices of two objects). So a mesh can be drawn after the call returns,
 *  before jo_3d_shared_end() at the latest
 *  @param mesh Mesh (given to the slave CPU: it must not change before jo_3d_shared_end())
 *  @remarks Always drawn by the master CPU: out of jo_3d_shared_begin(), or a mesh of more points than the slave CPU can
 *  draw (see jo_3d_slave_get_max_vertices()). A mesh sorted with the one before it (JO_3D_SORT_PREVIOUS) is drawn by the
 *  same CPU, after it. JO_3D_SHARED_MAX meshes (128 by default) can wait for the slave CPU
 */
void                                jo_3d_shared_mesh_draw(jo_3d_mesh * const mesh);

/** @brief End of the drawing of jo_3d_shared_begin(): waits until the slave CPU drew the meshes it was given
 *  @remarks The meshes that the command table of the slave CPU could not hold (JO_3D_SLAVE_MAX_COMMANDS) are drawn by the
 *  master CPU
 */
void                                jo_3d_shared_end(void);

/** @brief VDP1 commands kept for what is drawn after jo_3d_slave_end() (the weapon, the HUD): the polygons of the slave CPU
 *  don't take them. Without it, a frame full of polygons left no room for the HUD (and JO_DEBUG stopped the game: "Too many
 *  VDP1 commands in a frame")
 *  @param count Commands (0 by default)
 */
void                                jo_3d_slave_set_kept_commands(const int count);

#endif /* !JO_COMPILE_WITH_DUAL_CPU_SUPPORT */

#ifndef JO_COMPILE_WITH_DUAL_CPU_SUPPORT
/** @brief Without the second CPU (JO_COMPILE_WITH_DUAL_CPU_MODULE = 0): the meshes of a list are drawn at once */
static  __jo_force_inline void      jo_3d_shared_begin(void)
{
}

static  __jo_force_inline void      jo_3d_shared_mesh_draw(jo_3d_mesh * const mesh)
{
    jo_3d_mesh_draw(mesh);
}

static  __jo_force_inline void      jo_3d_shared_end(void)
{
}
#endif

/** @brief Add gouraud tables in the VDP1 VRAM (4 colors per table, one per vertex of a polygon)
 *  @param tables Colors (4 per table), or JO_NULL to only reserve the memory (black, in a sprite of its own)
 *  @param count Table count
 *  @return Address / 8 of the first table (gouraud_table of a polygon attribute, the next table is + 1), 0 if out of memory
 *  @remarks The tables use the memory of the sprites (2 tables per line of a sprite of 8 pixels wide).
 *  A color of a table is added to the color of the polygon: 16 for each component (JO_COLOR_SATURN_RGB(16, 16, 16)) doesn't change it
 */
unsigned short                      jo_3d_add_gouraud_tables(const jo_color * const tables, const unsigned int count);

/** @brief Give back gouraud tables of jo_3d_add_gouraud_tables() (jo_3d_free_model() gives back the tables of a model)
 *  @param adr Address / 8 returned by jo_3d_add_gouraud_tables()
 *  @param count Table count given to jo_3d_add_gouraud_tables()
 *  @remarks A small set with colors (a model of up to 256 polygons) is in a sprite shared by the small sets: given back in
 *  any order, its place is used again by the next small sets (the models of a streamed world, freed in any order). A bigger
 *  set, or a set added without colors, has its own sprite, given back when it is the last sprite: free them in the reverse
 *  order of their adding. Else it stays used (jo_sprite_free_from() of an earlier sprite gives it back)
 */
void                                jo_3d_free_gouraud_tables(const unsigned short adr, const unsigned int count);

/** @brief Tint the next meshes drawn by the master CPU: added to the colors of their gouraud tables (the light of a lamp on
 *  a character, see jo_3d_point_lights_sample()), jo_3d_set_tint(0, 0, 0) to stop
 *  @param r Red added (gouraud units, -31 to 31, steps of 2)
 *  @param g Green added
 *  @param b Blue added
 *  @remarks Only the polygons with a gouraud table. Each mesh keeps a few tinted copies of its tables in the VDP1 VRAM
 *  (a copy is written when a new tint is needed; a copy used in the frame is kept for it: the slave CPU draws with the
 *  copies, see jo_3d_slave_set_tint(). All the copies used in the frame: the nearest one, within 3 units, else no tint)
 */
void                                jo_3d_set_tint(const int r, const int g, const int b);

/** @brief The tint of the master CPU, packed (see jo_3d_set_tint()): 5 bits per component (signed, steps of 2), 0: none
 *  @remarks For jo_3d_set_packed_tint() and jo_3d_slave_set_tint(): the tint of an object sampled by the master CPU
 *  (jo_3d_point_lights_sample()), drawn by the slave CPU
 */
unsigned short                      jo_3d_get_tint(void);

/** @brief Tint the next meshes drawn by the master CPU (see jo_3d_set_tint())
 *  @param tint Packed tint (see jo_3d_get_tint()), 0: none
 */
void                                jo_3d_set_packed_tint(const unsigned short tint);

/** @brief Tint the next meshes drawn by the slave CPU (call it on the slave CPU)
 *  @param tint Packed tint (see jo_3d_get_tint()), 0: none
 *  @remarks The slave CPU writes no copy of the tables: it uses the nearest copy made by the master CPU (within 3 units),
 *  else no tint. The master CPU makes the copy of a tint before the job of the slave CPU with jo_3d_prepare_tint()
 */
void                                jo_3d_slave_set_tint(const unsigned short tint);

/** @brief Make the tinted copy of the gouraud tables of a mesh for the current tint of the master CPU (see
 *  jo_3d_set_tint()), for the slave CPU to draw it with this tint (jo_3d_slave_set_tint())
 *  @param mesh Mesh
 */
void                                jo_3d_prepare_tint(const jo_3d_mesh * const mesh);

/** @brief Environment map of a mesh (a reflection, like the paint of a car or a chrome weapon): its polygons set by
 *  jo_3d_set_mesh_polygon_environment() show a tile of a picture of the surroundings, the tile of the direction of their
 *  normal across the direction from the camera to the object. The picture is cut in tiles x tiles tiles: the tile (i, j)
 *  is for the normals that point to the left (i = 0) or to the right (i = tiles - 1), up (j = 0) or down
 *  (j = tiles - 1): the surroundings reflected by a mirror ball seen from the front (a "matcap"). The reflection moves on
 *  the object when the camera or the object turns, and when the object moves on the screen
 *  @param mesh Mesh (the normals of its polygons are computed)
 *  @param sprite_id The picture (RGB, or 256 colors: the palette of the sprites, the 640 pixels modes where the VDP1 draws
 *  8 bits a pixel; its width / tiles a multiple of 8 pixels)
 *  @param tiles Tiles on a side (4 to 8: more tiles, a smoother reflection on round objects)
 *  @return false if the picture can't be cut, or too many meshes have a reflection (8)
 *  @remarks The polygons of the mesh are drawn by the C loop of the master CPU (the matrix of the object: not the bones of
 *  a pose)
 */
bool                                jo_3d_set_mesh_environment(jo_3d_mesh * const mesh, const int sprite_id, const int tiles);

/** @brief A polygon shows the environment map of its mesh (see jo_3d_set_mesh_environment()): its gouraud table tints the
 *  reflection (16: the picture as it is); a picture of 256 colors: its colors as they are, in the palette of the sprites
 *  set now (jo_sprite_set_palette()), not lit
 *  @param mesh Mesh
 *  @param index Polygon
 *  @return false if the mesh has no environment map
 */
bool                                jo_3d_set_mesh_polygon_environment(jo_3d_mesh * const mesh, const unsigned int index);

/** @brief All the polygons of a mesh show its environment map (see jo_3d_set_mesh_polygon_environment()): an object all of
 *  chrome or of paint
 *  @param mesh Mesh
 *  @return false if the mesh has no environment map
 */
bool                                jo_3d_set_mesh_all_polygons_environment(jo_3d_mesh * const mesh);

/** @brief Smooth environment map: no facets, the color of the reflection read at each vertex (the mean normal of the
 *  polygons around it, the points at the same place welded: the same color on both sides of an edge) and blended over the
 *  polygons by the gouraud shading of the VDP1 (the picture seen through 32 x 32 cells: less detail than the tiles, the
 *  shape of a round object)
 *  @param mesh Mesh with an environment map of 32768 colors (see jo_3d_set_mesh_environment())
 *  @param smooth true: smooth, false: a tile per polygon again
 *  @return false if the mesh has no environment map of 32768 colors, or out of memory (12 bytes per point) or of VDP1
 *  VRAM (24 bytes per polygon: its gouraud tables)
 *  @remarks Each polygon has its own gouraud tables (one for each frame in progress): a mesh drawn twice in a frame shows
 *  the colors of its last draw (a reflection: draw a copy of the mesh, with fewer polygons). A polygon clipped by the near
 *  plane, its back face: its tile
 */
bool                                jo_3d_set_mesh_environment_smooth(jo_3d_mesh * const mesh, const bool smooth);

/** @brief Mirror: the polygons set by jo_3d_set_mesh_polygon_environment() or jo_3d_set_mesh_all_polygons_environment() show the exact
 *  part of a picture of the surroundings that their corners reflect (chrome, a paint like a mirror): a horizon goes on from a polygon
 *  to the next one, and the picture slides on the object when it turns
 *  @param mesh Mesh (in place of jo_3d_set_mesh_environment(); the normals of its polygons are computed)
 *  @param sprite_id The picture of a mirror ball seen from the front (see jo_3d_set_mesh_environment()), of 16 colors with its color
 *  lookup table (jo_sprite_add_4bits_lut()): 64 pixels wide at most, an even number of lines. More lines: a sharper horizon
 *  @return false if the picture is not one of these, or out of memory (16 bytes per point) or of VDP1 VRAM (17 times the picture:
 *  64 x 128, 68 KB)
 *  @remarks The tint of the mirror is in the color lookup table of its own copy of the picture: jo_3d_get_mesh_environment_sprite(),
 *  then jo_sprite_get_lut(). 32 bytes to write for another paint
 *  @remarks The details that the mirror hides (lamps, doors): a second mesh in the same place with these details only, drawn with a depth
 *  bias a little nearer (jo_3d_set_depth_bias()). Where they are dark (glass, lamps), sort the polygons of the mirror on their farthest
 *  corner and the ones of the details on their nearest one: a mirror covers a pixel more than its edge, a dotted line on the next part
 *  @remarks Its picture and its colors: Compiler/COMMON/jo_environment.py (a mirror, or a paint under a thick varnish)
 */
bool                                jo_3d_set_mesh_environment_mirror(jo_3d_mesh * const mesh, const int sprite_id);

/** @brief A mirror that shows the picture of another one, in other colors: many objects for the VRAM of one picture (the cars of a race,
 *  the levels of detail of an object)
 *  @param mesh Mesh (then jo_3d_set_mesh_polygon_environment() or jo_3d_set_mesh_all_polygons_environment(), as for
 *  jo_3d_set_mesh_environment_mirror())
 *  @param from A mesh with its mirror (jo_3d_set_mesh_environment_mirror())
 *  @param lut The colors: a color lookup table of 16 entries in the VDP1 VRAM (jo_sprite_get_lut()), JO_NULL: the ones of the picture
 *  @return false if the other mesh has no mirror, or out of memory (16 bytes per point)
 *  @remarks A mesh is drawn by one CPU at a time: a mesh of its own for each object when both draw them (jo_3d_slave_mesh_draw())
 */
bool                                jo_3d_share_mesh_environment_mirror(jo_3d_mesh * const mesh, const jo_3d_mesh * const from,
                                                                        const jo_color * const lut);

/** @brief The sprite that the polygons of an environment map show (its tiles, or the strips of a mirror)
 *  @param mesh Mesh
 *  @return The sprite, -1 if the mesh has no environment map
 */
int                                 jo_3d_get_mesh_environment_sprite(const jo_3d_mesh * const mesh);

/** @brief A polygon keeps its texture (or its color) and shines: the environment map of its mesh is added to it, like the varnish
 *  over the paint of a car. What is drawn in the texture (lamps, doors, a livery) is seen under the reflection
 *  @param mesh Mesh with an environment map of 32768 colors (see jo_3d_set_mesh_environment()): smooth from now on (see
 *  jo_3d_set_mesh_environment_smooth())
 *  @param index Polygon
 *  @return false if the mesh has no environment map of 32768 colors, or out of memory (4 bytes per point, 1 per polygon)
 *  @remarks The colors of the picture are added to the texture: 16 on a channel leaves it as it is, more lights it, less darkens it
 *  @remarks No polygon and no pixel more for the VDP1: the reflection is in the gouraud of the polygon (it replaces its own gouraud
 *  colors and its light). It is read at its vertices: round the shape where the reflection has to move
 *  @remarks The light added stops at 31 on the brightest texel of the polygons around a point: a texture that leaves room under 31
 *  shines more
 */
bool                                jo_3d_set_mesh_polygon_varnish(jo_3d_mesh * const mesh, const unsigned int index);

/** @brief The most shapes mixed at once (see jo_3d_mix_mesh_shapes()) */
# define JO_3D_MAX_MIXED_SHAPES             (6)

/** @brief A shape of a mesh, one block of memory: these counts, then its points and its normals (see jo_3d_create_mesh_shape()) */
typedef struct
{
    unsigned int                    point_count;
    unsigned int                    polygon_count;
    unsigned int                    shift;                  // The scale of its points: a value x 2^(8 + shift), in 16.16
}                                   jo_3d_mesh_shape;

/** @brief Keep the shape that a mesh has now (its points, the normals of its polygons and at its points), to come back to it or
 *  to mix it with others: see jo_3d_mix_mesh_shapes(). The shapes of a model: jo_3d_model_create_shape()
 *  @param mesh Mesh (the normals of its polygons are computed)
 *  @return The shape (6 bytes per polygon and 12 per point), JO_NULL if out of memory. Free it with jo_free()
 *  @remarks When a level loads, not at each frame
 */
jo_3d_mesh_shape                    *jo_3d_create_mesh_shape(jo_3d_mesh * const mesh);

/** @brief Keep only what a shape changes from another one: added to any shape by jo_3d_mix_mesh_shapes(), with any weight (an
 *  expression added to a face, a wave to a surface)
 *  @param shape Shape changed
 *  @param from Shape it is compared with (of the same mesh, about the same size)
 *  @return false if the shapes are not the ones of the same mesh, or not on the same scale (jo_3d_mesh_shape.shift)
 */
bool                                jo_3d_make_mesh_shape_difference(jo_3d_mesh_shape * const shape, const jo_3d_mesh_shape * const from);

/** @brief Give a mesh the sum of some shapes, each one x its weight: an object that turns into another one (2 shapes, the
 *  weights 1 - t and t), a face made of several expressions, a wave that runs on a surface (2 differences, the wave and the wave a
 *  quarter of a turn later, weighted by the cosine and the sine of the time). Its normals follow: its light, its reflections
 *  (jo_3d_set_mesh_environment(), smooth or not)
 *  @param mesh Mesh (its points and its normals are written: draw it after with jo_3d_mesh_draw())
 *  @param shapes Shapes of this mesh, or of a mesh with the same points and polygons (jo_3d_create_mesh_shape())
 *  @param weights A weight for each shape (JO_FIXED_1: the whole shape), JO_FIXED_1 in all; negative: the other way. The
 *         differences (jo_3d_make_mesh_shape_difference()) are not counted in the JO_FIXED_1
 *  @param count Number of shapes (their weights of 0 cost nothing, JO_3D_MAX_MIXED_SHAPES others)
 *  @return false if the shapes are not the ones of such a mesh, or there are too many
 *  @remarks At each frame if needed: the cost follows the points, the polygons and the shapes used. On the CPU that draws the mesh
 *  @remarks The coordinates stay in the ones of the largest shape: less than 2 times the farthest of its points from the origin
 */
bool                                jo_3d_mix_mesh_shapes(jo_3d_mesh * const mesh, const jo_3d_mesh_shape * const * const shapes, const jo_fixed * const weights, const int count);

/** @brief Live environment map: the scene reflected in real time, in a small image (see jo_3d_render_to_image_init()),
 *  over the middle of the picture (the reflections straight back and around them); the edge of the picture stays (the
 *  reflections that graze the object, what is behind it)
 *  @param mesh Mesh with an environment map of 32768 colors (see jo_3d_set_mesh_environment())
 *  @param live true: live (call jo_3d_draw_environment_reflection() at each frame), false: the picture again
 *  @return false if the render to image is not running, the map is not of 32768 colors, its picture or the image has
 *  more than 131070 pixels, or out of memory (14 bytes per block of 2 x 2 texels of the picture in the image)
 *  @remarks One live map at a time: the render to image has one image. The reflection is written into the picture: the
 *  other meshes with the same picture show it too (their own picture: a sprite for each)
 *  @remarks A pixel of the image fills 2 x 2 texels of the picture (a reflection of low resolution); only the pixels that
 *  changed are written in the VRAM
 */
bool                                jo_3d_set_mesh_environment_live(jo_3d_mesh * const mesh, const bool live);

/** @brief Draw the scene reflected by a live environment map (see jo_3d_set_mesh_environment_live()), at each frame
 *  after the object is drawn (its position: the reflection): a mirror across the direction from the camera to the object,
 *  seen at 160 degrees into the image of the render to image. The image of the frame before goes into its tiles
 *  @param mesh Mesh with a live environment map
 *  @param draw The function that draws the scene (camera with jo_3d_camera_look_at(), objects): without the object
 *  itself (its middle is the mirror), called once
 *  @remarks Master CPU, at the level of the camera (no object matrix pushed). What is behind the mirror is not drawn (the
 *  near plane at the distance of the object). Its cost: the scene drawn again (smaller: less VDP1 time), the copy of the
 *  image into the tiles (2 writes to the VRAM per pixel of the image that changed)
 */
void                                jo_3d_draw_environment_reflection(const jo_3d_mesh * const mesh, void (*draw)(void));

#endif /* !JO_COMPILE_WITH_3D_SUPPORT */

#ifdef __cplusplus
}
#endif

#endif /* !__JO_3D_H__ */

/*
** END OF FILE
*/
