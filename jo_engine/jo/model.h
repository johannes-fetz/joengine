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
/** @file model.h
 *  @author Johannes Fetz
 *
 *  @brief 3D models (.JOM files): meshes made with a 3D software, converted by Compiler/COMMON/jo_model.py
 *  @remarks The converter reads Wavefront OBJ files (and their MTL materials, see jo_model.py for the options of the
 *           materials) and writes a JOM file. The data of a JOM file are in the memory format of the Saturn (big endian,
 *           16.16 fixed point): the points and the polygons are copied as they are, nothing is converted when it is loaded
 *
 *  JOM file (all the values are big endian, the chunks are aligned on 4 bytes):
 *  @code
 *  Header (24 bytes)
 *    char[4]  "JOM1"
 *    u16      version (1)
 *    u16      reserved (0)
 *    fixed[3] center of the bounding sphere (16.16)
 *    fixed    radius of the bounding sphere
 *  Chunks, until the "END " chunk. A chunk: char[4] tag, u32 size of the data (multiple of 4), data.
 *  The loader skips the unknown chunks (newer versions of the converter)
 *    "TIMG"  (optional, first chunk) u32 count, then count x (char[16] name, u16 width, u16 height, u16 format,
 *            u16 reserved, then the pixels, 4 bytes aligned): embedded textures. Format 0 (RGB 555): width x height u16
 *            pixels, 0 is transparent. Format 1 (16 colors, jo_lut in the MTL): 16 u16 colors (RGB 555, the color 0 is
 *            transparent), then 2 pixels per byte (the left pixel in the high bits), see jo_sprite_add_4bits_lut()
 *            (jo_model.py --embed-textures). jo_3d_load_model() reads them one at a time and copies them in the VRAM
 *            (a texture already loaded by another model is skipped), they don't stay in the work RAM
 *    "PNTS"  u32 count, then count x (fixed x, fixed y, fixed z)               Points (Saturn axes: Y down)
 *    "QUAD"  u32 count, then count x (fixed nx, ny, nz, u16 v0, v1, v2, v3)    Polygons (jo_3d_polygon): normal and
 *                                                                            4 point indexes (a triangle: v3 = v2)
 *    "QMAT"  u32 count, then count x u16 (+ u16 pad if count is odd)           Material of each polygon
 *    "MATL"  u32 count, then count x jo_3d_material (32 bytes)                 Materials
 *    "TEXT"  u32 count, then count x char[16]                                  Textures: names (the embedded textures, or
 *                                                                            the files on the CD: .BIN or .TGA)
 *    "MLUT"  u32 count (materials), then count x s16 (+ pad)                   (optional) The color lookup table of each
 *                                                                            material: the index in "TEXT" of a 16 colors
 *                                                                            texture whose table it takes (-1: the
 *                                                                            table of its own texture). The same pixels
 *                                                                            in several colors, like the palettes of the
 *                                                                            VDP1 (a table alone: a texture of 8 x 1)
 *    "MPAL"  u32 count (materials), then count x u16 (+ pad)                   (optional) The color of each material in
 *                                                                            the palette of jo_3d_set_model_palette()
 *                                                                            (0xFFFF: none): a color index (1 to 255)
 *                                                                            without texture, the first color of a bank
 *                                                                            (a multiple of 16) for a 16 colors texture
 *                                                                            drawn in that bank. The models of the 640
 *                                                                            and 704 pixels modes (8 bits frame buffer)
 *    "NTAB"  u32 count, then count x (fixed x, fixed y, fixed z)               Normals (OBJ vn)
 *    "CNRM"  u32 count (4 x polygons), then count x u16 (+ pad)                Normal of each corner of each polygon
 *    "VCOL"  u32 count (points), then count x (fixed r, fixed g, fixed b)      Vertex colors (OBJ v x y z r g b), 1.0 = 0x10000
 *    "GOUR"  u32 count (4 x polygons), then count x u16 (+ pad)                Gouraud colors of the corners (RGB 555 of
 *                                                                            the vertex colors: 16 = texture unchanged)
 *    "GRUP"  u32 count, then count x jo_3d_model_group (24 bytes)              Groups (OBJ o and g): names, ranges of
 *                                                                            polygons and of the points used only by
 *                                                                            the group (for animations)
 *    "BONE"  u32 count, then count x jo_3d_bone (32 bytes)                     Rigid skeleton: each bone moves a group
 *                                                                            (its polygons use only its points), a
 *                                                                            parent is before its children
 *    "ANIM"  u32 count, then count x jo_3d_animation (28 bytes), then the keys Animations. The keys of an animation
 *                                                                            (at offset from the count): key_count x
 *                                                                            (fixed root x, y, z, then bones x
 *                                                                            (s16 angle x, y, z), + s16 pad if odd)
 *    "MRPH"  u32 count, u16 shift, u16 flags, then count x jo_3d_morph         Vertex animations (morph targets): the
 *            (28 bytes), then the frames                                     points of each frame. The frames of an
 *                                                                            animation (at offset from the count):
 *                                                                            frame_count x (points x (s16 x, y, z) of
 *                                                                            the points: value x 2^shift = 16.16 fixed;
 *                                                                            then, with the flag 1, polygons x u8:
 *                                                                            the normal of each polygon, an index in
 *                                                                            jo_3d_morph_normal(); 4 bytes aligned)
 *    "SKIN"  u32 count, then count x jo_3d_skin_point (8 bytes)                The points of a skeleton that follow 2
 *                                                                            bones (a skin that bends at the joints):
 *                                                                            the bone of their group and another one,
 *                                                                            weighted (see jo_3d_model_draw_pose())
 *    "END "  0
 *  @endcode
 */

#ifndef __JO_MODEL_H__
# define __JO_MODEL_H__

#ifdef __cplusplus
extern "C" {
#endif

#ifdef JO_COMPILE_WITH_3D_SUPPORT

/** @brief Version of the JOM files read by this engine */
# define JO_3D_MODEL_VERSION                    (1)

/*
** Material flags (jo_3d_material.flags, low 16 bits: the engine, high 16 bits: free for the program, see jo_model.py)
*/
/** @brief Material: drawn on both sides (JO_3D_DUAL_PLANE) */
# define JO_3D_MATERIAL_DUAL_PLANE              (1 << 0)
/** @brief Material: sorted with the nearest point (JO_3D_SORT_MIN) */
# define JO_3D_MATERIAL_SORT_MIN                (1 << 1)
/** @brief Material: sorted with the farthest point (JO_3D_SORT_MAX) */
# define JO_3D_MATERIAL_SORT_MAX                (1 << 2)
/** @brief Material: sorted with the depth of the previous polygon of the model (JO_3D_SORT_PREVIOUS): a decal drawn over the
 *  face before it (a grille, a sign), whatever their nearest points */
# define JO_3D_MATERIAL_SORT_PREVIOUS           (JO_3D_MATERIAL_SORT_MIN | JO_3D_MATERIAL_SORT_MAX)
/** @brief Material: gouraud shading with the vertex colors ("GOUR" chunk) */
# define JO_3D_MATERIAL_GOURAUD                 (1 << 3)
/** @brief Material: half transparent */
# define JO_3D_MATERIAL_HALF_TRANSPARENT        (1 << 4)
/** @brief Material: screen doors (mesh) */
# define JO_3D_MATERIAL_SCREEN_DOORS            (1 << 5)
/** @brief Material: lit by the light of the engine (jo_3d_light()) */
# define JO_3D_MATERIAL_LIGHT                   (1 << 6)
/** @brief Material: texture flipped horizontally */
# define JO_3D_MATERIAL_FLIP_H                  (1 << 7)
/** @brief Material: texture flipped vertically */
# define JO_3D_MATERIAL_FLIP_V                  (1 << 8)
/** @brief Material: the texture stops each line after its last visible pixel (jo_sprite_add_end_codes()) */
# define JO_3D_MATERIAL_END_CODES               (1 << 9)
/** @brief Material: smaller copies of the texture far away (jo_3d_set_texture_mipmaps()) */
# define JO_3D_MATERIAL_MIPMAPS                 (1 << 10)
/** @brief Material: the polygons near the camera are drawn in parts (jo_3d_set_texture_subdivision()) */
# define JO_3D_MATERIAL_SUBDIVISION             (1 << 11)
/** @brief Material: drawn in parts near the camera, the parts sorted with the whole polygon
 *  (jo_3d_set_texture_subdivision_near_only(), MTL: jo_subdivision 2) */
# define JO_3D_MATERIAL_SUBDIVISION_NEAR        (1 << 12)
/** @brief Material: the VDP1 reads every other texel of a texture drawn smaller than it is (JO_VDP1_HIGH_SPEED_SHRINK,
 *  MTL: jo_high_speed_shrink 1; all the textures: jo_3d_set_high_speed_shrink()) */
# define JO_3D_MATERIAL_HIGH_SPEED_SHRINK       (1 << 13)
/** @brief Material: the finer tiles of the texture too (jo_3d_set_texture_subdivision_fine(), MTL: jo_subdivision 3): the part
 *  of a polygon through the near plane squeezed by 2 texels at most instead of 8 (a ground magnified next to the camera) */
# define JO_3D_MATERIAL_SUBDIVISION_FINE        (1 << 14)
/** @brief First flag of the program (bits 16 to 31, MTL: jo_user) */
# define JO_3D_MATERIAL_USER(N)                 (1 << (16 + (N)))

/** @brief Material of a model (the same layout as the file: 32 bytes) */
typedef struct
{
    char                                    name[16];       // MTL newmtl (truncated, ended by a zero)
    unsigned char                           r;              // Color (MTL Kd): the polygons without texture
    unsigned char                           g;
    unsigned char                           b;
    unsigned char                           shine;          // MTL Ns (0 to 255, for the program)
    short                                   texture;        // Index in the textures of the model, -1: no texture
    unsigned short                          subdivision_error; // MTL jo_subdivision_error (pixels, see
                                                            // jo_3d_set_texture_subdivision_error()), 0: the default
    unsigned int                            flags;          // JO_3D_MATERIAL_xxx
    unsigned int                            user;           // MTL jo_value (for the program)
}                                           jo_3d_material;

/** @brief Group of a model: OBJ o or g (the same layout as the file: 24 bytes) */
typedef struct
{
    char                                    name[16];
    unsigned short                          first_point;
    unsigned short                          point_count;    // The points used only by the group (from first_point)
    unsigned short                          first_polygon;
    unsigned short                          polygon_count;
}                                           jo_3d_model_group;

/** @brief Bones of a model at most (jo_3d_pose) */
# define JO_3D_MAX_BONES                        (32)
/** @brief jo_3d_bone.group: the bone has no polygons */
# define JO_3D_BONE_NO_GROUP                    (0xFFFF)
/** @brief jo_3d_animation.flags: the last key goes back to the first one */
# define JO_3D_ANIMATION_LOOP                   (1 << 0)
/** @brief Ticks of the animations per second (the time of jo_3d_model_get_pose()) */
# define JO_3D_ANIMATION_TICKS_PER_SECOND       (JO_CORE_TICKS_PER_SECOND)

/** @brief Bone of a rigid skeleton (the same layout as the file: 32 bytes) */
typedef struct
{
    char                                    name[16];
    unsigned short                          group;          // Group moved by the bone (JO_3D_BONE_NO_GROUP: none)
    short                                   parent;         // Index of the parent bone, -1: root
    jo_pos3D_fixed                          pivot;          // Joint (model space): the bone turns around it
}                                           jo_3d_bone;

/** @brief Animation of a skeleton (the same layout as the file: 28 bytes) */
typedef struct
{
    char                                    name[16];
    unsigned short                          key_count;
    unsigned short                          key_ticks;      // Time between 2 keys (1/60 s)
    unsigned short                          flags;          // JO_3D_ANIMATION_xxx
    unsigned short                          duplicate;      // 0 in the file. Set at the loading: 1 when an animation before
                                                            // has the same name (see jo_3d_model_is_animation())
    unsigned int                            offset;         // Keys: offset from the count of the "ANIM" chunk
}                                           jo_3d_animation;

/** @brief jo_3d_morph.flags: the last frame goes back to the first one */
# define JO_3D_MORPH_LOOP                       (1 << 0)
/** @brief Directions of the normals of the vertex animations (see jo_3d_morph_normal()) */
# define JO_3D_MORPH_NORMALS                    (256)

/** @brief Vertex animation (morph targets: the position of each point at each frame, the same layout as the file: 28
 *  bytes). Unlike a skeleton, the surface bends (a knee, a cloth, a face): see jo_3d_model_draw_morph() */
typedef struct
{
    char                                    name[16];
    unsigned short                          frame_count;
    unsigned short                          frame_ticks;    // Time between 2 frames (1/60 s)
    unsigned short                          flags;          // JO_3D_MORPH_xxx
    unsigned short                          duplicate;      // 0 in the file. Set at the loading: 1 when a vertex animation
                                                            // before has the same name
    unsigned int                            offset;         // Frames: offset from the count of the "MRPH" chunk
}                                           jo_3d_morph;

/** @brief jo_3d_skin_point.weight: 1.0 */
# define JO_3D_SKIN_ONE                         (32768)

/** @brief A point of a skeleton that follows 2 bones (the same layout as the file: 8 bytes): drawn by the bone of its
 *  group, moved toward where the other bone puts it (the knee between the thigh and the shin) */
typedef struct
{
    unsigned short                          point;          // Index of the point
    unsigned char                           bone;           // The bone of its group (the bone that draws it)
    unsigned char                           other;          // The other bone (its parent or a child)
    unsigned short                          weight;         // Weight of the other bone (JO_3D_SKIN_ONE: 1.0)
    unsigned short                          reserved;       // 0
}                                           jo_3d_skin_point;

/** @brief Pose of a skeleton: the angles of the bones (see jo_3d_model_get_pose() and jo_3d_model_draw_pose()) */
typedef struct
{
    jo_pos3D_fixed                          root;           // Offset of the whole model
    jo_angle                                angles[JO_3D_MAX_BONES][3];  // Around X, Y, Z (0x10000 = 360 degrees)
}                                           jo_3d_pose;

/** @brief Called by jo_3d_model_draw_pose() after each bone is drawn, with the matrix of the bone (the program draws a
 *         weapon in a hand, a muzzle flash...)
 *  @param bone Index of the bone
 *  @param param Parameter of jo_3d_model_draw_pose()
 *  @param matrix Matrix of the bone (4 rows of 3, see jo_3d_transform_point_by()); the current matrix is not the one of
 *         the bone
 */
typedef void                                (*jo_3d_bone_callback)(const int bone, void * const param, const jo_fixed (* const matrix)[3]);

/** @brief 3D model loaded from a JOM file */
typedef struct
{
    jo_3d_mesh                              *mesh;              // Drawn with jo_3d_mesh_draw()
    jo_pos3D_fixed                          center;             // Bounding sphere (see jo_3d_is_sphere_visible())
    jo_fixed                                radius;
    unsigned int                            material_count;
    jo_3d_material                          *materials;
    unsigned short                          *polygon_materials; // Material of each polygon
    unsigned int                            texture_count;
    int                                     *textures;          // Sprite ids
    short                                   *material_luts;     // The texture whose color lookup table each material
                                                                // takes ("MLUT" chunk: an index in textures, -1: its
                                                                // own), JO_NULL: none
    unsigned int                            normal_count;       // 0: no normals
    jo_pos3D_fixed                          *normals;
    unsigned short                          *corner_normals;    // 4 per polygon: index in normals (JO_NULL: none)
    jo_pos3D_fixed                          *vertex_colors;     // r, g, b per point, 1.0 = JO_FIXED_1 (JO_NULL: none)
    unsigned short                          gouraud_tables;     // First gouraud table (polygon k: + k), 0: none
    unsigned short                          gouraud_table_count;
    unsigned int                            group_count;
    jo_3d_model_group                       *groups;
    unsigned int                            bone_count;         // 0: no skeleton
    jo_3d_bone                              *bones;
    signed char                             *bone_children;     // First child of each bone, then the next sibling of
                                                                // each bone (-1: none)
    unsigned int                            animation_count;
    jo_3d_animation                         *animations;
    const unsigned char                     *animation_data;    // The "ANIM" chunk from its count
    unsigned int                            morph_count;        // Vertex animations (0: none)
    jo_3d_morph                             *morphs;
    const unsigned char                     *morph_data;        // The "MRPH" chunk from its count
    unsigned int                            morph_frame_size;   // Bytes of a frame
    unsigned short                          morph_shift;        // A value of a frame x 2^shift: 16.16 fixed
    bool                                    morph_normals;      // The frames have the normals of the polygons
    jo_3d_polygon_data                      *morph_draw[2];     // What jo_3d_model_draw_morph() draws, for the master CPU
                                                                // and the slave CPU (one block each: the points
                                                                // interpolated; the polygons with the normals of the frame
                                                                // if some are lit, else the ones of the model; the
                                                                // attributes of the model), and jo_3d_model_draw_pose()
                                                                // with a skin (its points moved by 2 bones)
    unsigned int                            skin_count;         // Points that follow 2 bones (0: a rigid skeleton)
    const jo_3d_skin_point                  *skin;
    void                                    *file;              // Data of the file (jo_3d_load_model(): the points, the
                                                                // polygons, etc are in it), JO_NULL: copies
    bool                                    file_not_owned;     // The data of the file belong to the caller
                                                                // (jo_3d_create_model_in_place()): not freed with the model
    bool                                    single_block;       // The model, its mesh, the attributes and the texture ids
                                                                // in one memory block (jo_3d_create_model_in_place())
    void                                    *fast_block;        // Copy of the points, the polygons, the bones and the
                                                                // groups in the high work RAM (see
                                                                // jo_3d_model_use_fast_memory()), JO_NULL: none
}                                           jo_3d_model;

/** @brief The color lookup table of a material of a model (a 16 colors texture drawn with the table of another one: the
 *  texture of a team, of a state, of a light)
 *  @param model Model
 *  @param material Index of the material
 *  @return Sprite Id of the texture whose table the material uses (jo_sprite_get_lut()), -1: the table of its own texture
 */
static  __jo_force_inline int               jo_3d_model_material_lut(const jo_3d_model * const model, const unsigned int material)
{
    return (model->material_luts == (short *)0 || model->material_luts[material] < 0 ? -1 :
            model->textures[model->material_luts[material]]);
}

/** @brief Create a model from the content of a JOM file
 *  @param data Content of the file (4 bytes aligned)
 *  @param size Size in bytes
 *  @return The model, JO_NULL if the file is wrong or if out of memory
 *  @remarks The embedded textures ("TIMG" chunk) are copied to the VRAM, the other textures are loaded from the CD (see
 *           jo_3d_model_texture()). The data can be freed after the call
 */
jo_3d_model                                 *jo_3d_create_model_from_memory(const unsigned char * const data, const unsigned int size);

/** @brief Create a model that uses the content of a JOM file in place (like jo_3d_load_model(): the points, the polygons,
 *  the materials are not copied): much faster than jo_3d_create_model_from_memory() for many models (a level read in one
 *  block: 4 memory blocks per model instead of about 12), and smaller
 *  @param data Content of the file (4 bytes aligned), kept by the caller as long as the model exists
 *  @param size Size in bytes
 *  @return The model, JO_NULL if the file is wrong or if out of memory
 *  @remarks jo_3d_free_model() does not free the data
 */
jo_3d_model                                 *jo_3d_create_model_in_place(const unsigned char * const data, const unsigned int size);

/** @brief Find a chunk in the content of a JOM file (a chunk of the program too: the loader skips the chunks it doesn't
 *  know)
 *  @param data Content of the file (4 bytes aligned): model->file of a model that keeps it (jo_3d_load_model(),
 *  jo_3d_create_model_in_place())
 *  @param tag Tag of the chunk (4 characters, example: "GOUR")
 *  @param size Size of the data of the chunk (output, JO_NULL: not wanted)
 *  @return The data of the chunk (after its tag and its size), JO_NULL if the file has no such chunk
 */
const unsigned char                         *jo_3d_model_find_chunk(const void * const data, const char * const tag, unsigned int * const size);

/** @brief The gouraud colors of the polygons in the content of a JOM file ("GOUR" chunk)
 *  @param data Content of the file (4 bytes aligned)
 *  @param polygon_count Polygons of the model
 *  @return polygon_count x 4 colors (RGB 555, 16: the texture unchanged), JO_NULL if the file has none for these polygons
 */
const unsigned short                        *jo_3d_model_file_gouraud_colors(const void * const data, const unsigned int polygon_count);

/** @brief The gouraud colors of a model as they were loaded: a game that writes its gouraud tables again (a light on a car)
 *  starts from them (its tables in the VRAM may not be written yet)
 *  @param model Model that keeps the content of its file (jo_3d_load_model(), jo_3d_create_model_in_place())
 *  @return polygons x 4 colors, JO_NULL if the model has no gouraud colors or keeps no file (jo_3d_create_model_from_memory())
 */
static  __jo_force_inline const unsigned short  *jo_3d_model_gouraud_colors(const jo_3d_model * const model)
{
    if (model == JO_NULL || model->gouraud_tables == 0 || model->file == JO_NULL)
        return (JO_NULL);
    return (jo_3d_model_file_gouraud_colors(model->file, model->mesh->data.polygon_count));
}

/** @brief Colors of a model swapped for a tint (a livery: each car of a race in its colors, one model in the VRAM). The
 *  16 colors textures get a tinted copy of their color lookup table, the polygons without texture a tinted color
 */
typedef struct
{
    unsigned short                          *polygons;          // The polygons in a color of the livery (or with a table)
    unsigned short                          *own_colors;        // Their colors (or tables) in the model
    unsigned short                          *colors;            // Their colors (or tables) in the livery
    unsigned int                            polygon_count;
}                                           jo_3d_model_livery;

/** @brief A color of a model that takes the tint of a livery (see jo_3d_model_make_livery())
 *  @param color Color of the model (a color of a 16 colors table, or of a polygon without texture)
 *  @return true to swap it
 */
typedef bool                                (*jo_3d_model_livery_color)(const jo_color color);

/** @brief Make a livery of a model: its colors chosen by a function in a tint, as bright as they are (the brightest
 *  channel of a color gives the level of the tint)
 *  @param model Model
 *  @param livery The livery to fill (free it with jo_3d_model_free_livery())
 *  @param tint Color of the livery
 *  @param is_livery_color The colors to swap
 *  @return false if out of memory or sprites
 *  @remarks Each texture with a swapped color takes a sprite (a tiny texture that holds the tinted table): free the
 *  sprites added after the model before the model
 */
bool                                        jo_3d_model_make_livery(const jo_3d_model * const model, jo_3d_model_livery * const livery,
                                                                    const jo_color tint, const jo_3d_model_livery_color is_livery_color);

/** @brief Draw the next copies of a model in a livery (call it before each copy drawn in its colors)
 *  @param model Model of the livery
 *  @param livery Livery made by jo_3d_model_make_livery()
 */
void                                        jo_3d_model_wear_livery(jo_3d_model * const model, const jo_3d_model_livery * const livery);

/** @brief Draw the next copies of a model in its own colors after a livery
 *  @param model Model of the livery
 *  @param livery Any livery of the model made by jo_3d_model_make_livery()
 */
void                                        jo_3d_model_take_off_livery(jo_3d_model * const model, const jo_3d_model_livery * const livery);

/** @brief Free the memory of a livery (not its sprites, see jo_3d_model_make_livery())
 *  @param livery Livery made by jo_3d_model_make_livery()
 */
void                                        jo_3d_model_free_livery(jo_3d_model_livery * const livery);

/** @brief Write the same colors in the color lookup table of each 16 colors texture of a model: a car painted again, a uniform. Its
 *  generator keeps the same places for the paint in all the tables. No texture to copy, at any time
 *  @param model Model
 *  @param first The first place to write (1 to 15: the color 0 is transparent)
 *  @param colors The colors
 *  @param count Colors to write
 *  @remarks The textures are shared by their name: the other models that use them change too. A model in many colors at once: see
 *  jo_3d_model_make_livery()
 */
void                                        jo_3d_model_write_colors(const jo_3d_model * const model, const int first, const jo_color * const colors,
                                                                     const int count);

/** @brief Environment map on the polygons of a model whose material has a flag (the paint and the glass of a car, see
 *  jo_3d_set_mesh_environment())
 *  @param model Model
 *  @param sprite_id The picture of the surroundings (RGB)
 *  @param tiles Tiles on a side (4 to 8)
 *  @param material_flags Flags of the materials (jo_3d_material.flags, example: JO_3D_MATERIAL_USER(0)): the polygons of
 *  a material with one of them show the environment map
 *  @return false if the model is JO_NULL, the sprite -1, or if the mesh can't have this environment map (see
 *  jo_3d_set_mesh_environment())
 */
bool                                        jo_3d_model_set_environment(jo_3d_model * const model, const int sprite_id, const int tiles,
                                                                        const unsigned int material_flags);

/** @brief Mirror on the polygons of a model whose material has a flag, its picture shared with another mirror (see
 *  jo_3d_share_mesh_environment_mirror())
 *  @param model Model
 *  @param from A mesh with its mirror (jo_3d_set_mesh_environment_mirror())
 *  @param lut Its colors (a color lookup table in the VDP1 VRAM: jo_sprite_get_lut()), JO_NULL: the ones of the picture
 *  @param material_flags Flags of the materials (see jo_3d_model_set_environment())
 *  @return false if the model is JO_NULL, the other mesh has no mirror, or out of memory
 */
bool                                        jo_3d_model_share_mirror(jo_3d_model * const model, const jo_3d_mesh * const from, const jo_color * const lut,
                                                                     const unsigned int material_flags);

/** @brief Varnish on the polygons of a model whose material has a flag: their textures stay, the environment map of the model is added
 *  to them (see jo_3d_set_mesh_polygon_varnish())
 *  @param model Model with an environment map (see jo_3d_model_set_environment(), its material_flags 0: only varnish)
 *  @param material_flags Flags of the materials (see jo_3d_model_set_environment())
 *  @return false if the model is JO_NULL or has no materials, or if a polygon can't be varnished
 */
bool                                        jo_3d_model_set_varnish(jo_3d_model * const model, const unsigned int material_flags);

#ifdef JO_COMPILE_WITH_FS_SUPPORT

/** @brief Maximum of memory blocks of a pool of models */
# define JO_3D_MODEL_POOL_MAX_BLOCKS            (256)

/** @brief Models read one after the other from a file (the parts of a level) into big memory blocks, used in place
 *  (jo_3d_create_model_in_place()): no copy, no small memory blocks for each model. Measured (a 3D game, about 1000
 *  models): the copies of jo_3d_create_model_from_memory() took 11 s (about 12 memory blocks each, every block allocated
 *  after a search among the ones before)
 */
typedef struct
{
    unsigned char                           *block;             // Free place in the current block
    unsigned int                            left;               // Bytes left in it
    unsigned int                            bytes_left;         // Bytes of the models not read yet (a block no bigger than
                                                                // them), 0: unknown
    unsigned int                            block_size;
    int                                     block_count;
    unsigned char                           *blocks[JO_3D_MODEL_POOL_MAX_BLOCKS];
}                                           jo_3d_model_pool;

/** @brief Start a pool of models
 *  @param pool Pool
 *  @param block_size Size of its memory blocks (64 KB for example: a bigger model has a block of its size)
 *  @param bytes Bytes of all the models it will read, each one rounded up to 4 bytes: the last block is no bigger than the
 *  models left (0: unknown)
 */
void                                        jo_3d_model_pool_init(jo_3d_model_pool * const pool, const unsigned int block_size,
                                                                  const unsigned int bytes);

/** @brief Read the next model of a file (the content of a JOM file, see jo_3d_create_model_in_place()) into a pool
 *  @param pool Pool
 *  @param file File open at the model (many small models: a bigger read buffer, see jo_fs_set_read_sector_count())
 *  @param size Size of the model in the file (the next one starts after it, rounded up to 4 bytes)
 *  @return The model (free it with jo_3d_free_model()), JO_NULL if size is 0, the read failed, the model is wrong or out of
 *  memory
 *  @remarks The chunks used only while the model is created, when they are the last ones of the file ("TIMG", "TEXT",
 *  "GOUR": the textures and the gouraud tables are in the VRAM now), are given back: the next model is read over them
 *  (jo_3d_model_gouraud_colors() gives JO_NULL for such a model)
 */
jo_3d_model                                 *jo_3d_model_pool_read(jo_3d_model_pool * const pool, jo_file * const file, const unsigned int size);

/** @brief Free the memory blocks of a pool (after its models: jo_3d_free_model())
 *  @param pool Pool (empty after the call)
 */
void                                        jo_3d_model_pool_free(jo_3d_model_pool * const pool);

/** @brief Load a model (JOM file) from the current directory of the CD
 *  @param filename File name (example: "MODEL.JOM")
 *  @return The model, JO_NULL if the file is not found, wrong or if out of memory
 *  @remarks Free it with jo_3d_free_model()
 *  @remarks The model uses the data of the file (one memory block: the points and the polygons are not copied)
 *  @remarks Embedded textures (jo_model.py --embed-textures): read one at a time and copied to the VRAM, they don't stay in
 *           the work RAM
 */
jo_3d_model                                 *jo_3d_load_model(const char * const filename);

#ifdef JO_COMPILE_WITH_3D_SMOOTH_LIGHT_SUPPORT
/** @brief Light a model at its vertices: a round shape without the steps of a level of light per polygon (see
 *  jo_3d_set_mesh_smooth_light(), JO_COMPILE_WITH_3D_SMOOTH_LIGHT_MODULE = 1 in the makefile)
 *  @param model Model drawn by jo_3d_model_draw() (not its vertex animations or its poses)
 *  @param enabled true: lit at its vertices, false: one level per polygon again
 *  @return false if out of memory, of gouraud tables or of meshes
 */
static  __jo_force_inline bool              jo_3d_model_set_smooth_light(const jo_3d_model * const model, const bool enabled)
{
    return (jo_3d_set_mesh_smooth_light(model->mesh, enabled));
}
#endif

/** @brief The next models created or loaded get a gouraud table per polygon, in the order of the polygons (default: the
 *  polygons with the same 4 colors share a table): for a model whose tables the game writes again polygon by polygon (the
 *  light on a car)
 *  @param unique true: a table per polygon
 *  @remarks Shared, the tables of a model are fewer than its polygons: a game that wrote a table per polygon from the
 *  first one wrote over the tables (and the color lookup tables of the textures) that follow them in the VRAM
 */
void                                        jo_3d_set_unique_gouraud_tables(const bool unique);

/** @brief The palette of the materials of the next models loaded or created ("MPAL" chunk, jo_mesh.py Material palette):
 *  a material of a palette color gets the color of this palette, a 16 colors texture its colors in a bank of 16 colors of
 *  this palette (in place of its color lookup table), lit by the palette lighting (see jo_3d_set_palette_light())
 *  @param palette The palette (jo_palette_load(), the palette of the screen in the 640 and 704 pixels modes:
 *  jo_core_set_screen_palette()), JO_NULL: the RGB colors and the color lookup tables of the materials (the default)
 *  @remarks The VDP1 of the 640 and 704 pixels modes draws 8 bits per pixel: only the colors of a palette are displayed
 */
void                                        jo_3d_set_model_palette(const jo_palette * const palette);

/** @brief The next models created or loaded draw without gouraud only the polygons whose 4 gouraud colors leave the
 *  texels as they are (16, 16, 16 each): the same picture (see jo_3d_set_uniform_gouraud_skipped(), on by default, that
 *  does it too)
 *  @param skipped true: only those polygons without gouraud; false: all the polygons keep their gouraud table
 *  @remarks Not for a model whose tables the game writes again (a light, a tint): those polygons have no table any more.
 *  Not with jo_3d_set_unique_gouraud_tables()
 */
void                                        jo_3d_set_neutral_gouraud_skipped(const bool skipped);

/** @brief The next models created or loaded draw without gouraud the polygons whose 4 gouraud colors are the same (a
 *  flat light), the light put in their color: the same picture, the VDP1 draws them faster (default: on)
 *  @param skipped true: those polygons without gouraud (the neutral ones too, see jo_3d_set_neutral_gouraud_skipped());
 *  false: all the polygons keep their gouraud table (the models that the game tints or lights by their tables, see
 *  below)
 *  @remarks An untextured polygon: its RGB color + the light. A texture of 16 colors (color lookup table): a copy of
 *  the table with the light, shared by all the models (a block of the VRAM of its own: 256 copies, 8 KB, made at the
 *  first copy; full, the next polygons keep their gouraud; the copies forgotten when this block is among the sprites
 *  freed). A color lookup table changed later (jo_sprite_get_lut()): its copies keep the colors of their creation. The
 *  other textures (RGB, palette) and the lit polygons
 *  (JO_3D_MATERIAL_LIGHT) keep their gouraud, the models of the entities (a tint) and of the cells (the point lights)
 *  too
 *  @remarks Load between jo_3d_set_uniform_gouraud_skipped(false) and (true) a model that the game tints
 *  (jo_3d_set_tint()), adds to the point lights (jo_3d_point_lights_add_mesh()), whose gouraud tables or polygon colors
 *  it writes again: the polygons without gouraud would not get the tint or the light, a color changed would lose the
 *  light put in it. Not with jo_3d_set_unique_gouraud_tables() (those models keep all their tables)
 */
void                                        jo_3d_set_uniform_gouraud_skipped(const bool skipped);

/** @brief Get the sprite id of a texture of the models (loaded the first time: a texture shared by several models,
 *         or by the program, is loaded once)
 *  @param filename File name on the CD (.BIN: jo_sprite_add_bin(), .TGA: jo_sprite_add_tga())
 *  @return Sprite id, -1 if not loaded
 *  @remarks The transparent color is JO_COLOR_Transparent
 */
int                                         jo_3d_model_texture(const char * const filename);

/** @brief Get the sprite id of a texture already loaded by the models (embedded in a model, or loaded by
 *         jo_3d_model_texture()), without loading it
 *  @param name Name of the texture (its file name, or its name in the model)
 *  @return Sprite id, -1 if no model has this texture
 */
int                                         jo_3d_model_loaded_texture(const char * const name);

#endif

/** @brief Free a model (the textures stay loaded)
 *  @param model Model
 */
void                                        jo_3d_free_model(jo_3d_model * const model);

/** @brief Free the sprites added since a sprite (the textures of the models loaded since, their tiles and smaller copies,
 *  their gouraud tables, the sprites added by the program): the VRAM of the VDP1 is given back
 *  @param sprite_id First sprite to free (jo_sprite_count() before the models were loaded)
 *  @remarks Call it after the models were freed (jo_3d_free_model()): a level loaded and freed again and again, with
 *  its models, would use up the VRAM otherwise (the gouraud tables of a model are new sprites at each load)
 */
void                                        jo_3d_model_free_textures_from(const int sprite_id);

/** @brief Find a group of a model
 *  @param model Model
 *  @param name Name of the group (OBJ o or g)
 *  @return The group, JO_NULL if not found
 */
const jo_3d_model_group                     *jo_3d_model_find_group(const jo_3d_model * const model, const char * const name);

/** @brief Find a bone of a model
 *  @param model Model
 *  @param name Name of the bone
 *  @return Index of the bone, -1 if not found
 */
int                                         jo_3d_model_find_bone(const jo_3d_model * const model, const char * const name);

/** @brief Find an animation of a model
 *  @param model Model
 *  @param name Name of the animation
 *  @return Index of the animation, -1 if not found
 */
int                                         jo_3d_model_find_animation(const jo_3d_model * const model, const char * const name);

/** @brief Check if an animation is the one jo_3d_model_find_animation() finds for a name (faster: the name of this one is
 *  compared, the ones before it only when it matches)
 *  @param model Model
 *  @param animation Index of the animation
 *  @param name Name (case insensitive)
 *  @return true if jo_3d_model_find_animation(model, name) == animation
 */
bool                                        jo_3d_model_is_animation(const jo_3d_model * const model, const int animation, const char * const name);

/** @brief Duration of an animation
 *  @param model Model
 *  @param animation Index of the animation
 *  @return Ticks (1/60 s): a loop goes back to its first key at this time, the other animations stay on their last key
 */
int                                         jo_3d_model_animation_duration(const jo_3d_model * const model, const int animation);

/** @brief Pose of a skeleton at a time of an animation (the keys are interpolated)
 *  @param model Model
 *  @param animation Index of the animation, -1: the bones don't turn (the pose of the OBJ)
 *  @param time Ticks (1/60 s) from the start of the animation
 *  @param pose Pose
 */
void                                        jo_3d_model_get_pose(const jo_3d_model * const model, const int animation, int time,
                                                                 jo_3d_pose * const pose);

/** @brief Blend 2 poses (a smooth change of animation)
 *  @param model Model
 *  @param pose First pose, the result
 *  @param other Second pose
 *  @param weight Weight of the second pose (0 to 256)
 */
void                                        jo_3d_pose_blend(const jo_3d_model * const model, jo_3d_pose * const pose,
                                                             const jo_3d_pose * const other, const int weight);

/** @brief Draw a model with a skeleton with the current matrix
 *  @param model Model
 *  @param pose Pose (JO_NULL: the pose of the OBJ)
 *  @param callback Called after each bone is drawn, with the matrix of the bone (JO_NULL: none)
 *  @param param Parameter of the callback
 *  @remarks With a skin ("SKIN", jo_model.py by default when polygons join 2 bones, or the weights of a glTF file): the
 *           points near a joint follow both bones (computed for each draw in a buffer of the model, see
 *           model->morph_draw), the skin bends instead of folding like rigid parts
 */
void                                        jo_3d_model_draw_pose(const jo_3d_model * const model, const jo_3d_pose * const pose,
                                                                  const jo_3d_bone_callback callback, void * const param);

/** @brief Draw a model with a skeleton in a pose on the slave CPU (call it on the slave CPU, see jo_3d_model_draw_pose())
 *  @param model Model
 *  @param pose Pose (JO_NULL: the pose of the OBJ)
 *  @param callback Called after each bone (JO_NULL: none; on the slave CPU: what it writes is read by the master CPU
 *         without its cache)
 *  @param param Parameter of the callback
 *  @param hidden_bones Bones not drawn (bits, see jo_3d_model_set_hidden_bones())
 *  @remarks The tint of the slave CPU (see jo_3d_slave_set_tint())
 */
void                                        jo_3d_slave_model_draw_pose(const jo_3d_model * const model, const jo_3d_pose * const pose,
                                                                        const jo_3d_bone_callback callback, void * const param,
                                                                        const unsigned int hidden_bones);

/** @brief Bones not drawn by the next jo_3d_model_draw_pose() (a hat shot off the head of a character: its bone hidden, the hat
 *  drawn alone where it falls: the other bones hidden)
 *  @param mask Bit k: the polygons of the bone k hidden (its children are drawn), 0: all drawn
 */
void                                        jo_3d_model_set_hidden_bones(const unsigned int mask);

/** @brief Find a vertex animation of a model
 *  @param model Model
 *  @param name Name of the vertex animation (case insensitive)
 *  @return Index of the vertex animation, -1 if not found
 */
int                                         jo_3d_model_find_morph(const jo_3d_model * const model, const char * const name);

/** @brief Duration of a vertex animation
 *  @param model Model
 *  @param morph Index of the vertex animation
 *  @return Ticks (1/60 s): a loop goes back to its first frame at this time, the other ones stay on their last frame
 */
int                                         jo_3d_model_morph_duration(const jo_3d_model * const model, const int morph);

/** @brief Memory of the animations of a model: its vertex animations, and its skeleton (the bones, the keys of the
 *  animations, the skin)
 *  @param model Model
 *  @return Bytes
 */
unsigned int                                jo_3d_model_animation_size(const jo_3d_model * const model);

/** @brief Draw a model with the current matrix, its points at a time of a vertex animation (the 2 frames around it are
 *  interpolated)
 *  @param model Model
 *  @param morph Index of the vertex animation (see jo_3d_model_find_morph()), -1 or wrong: the points of the OBJ
 *  @param time Ticks (1/60 s) from the start of the animation
 *  @remarks The points are interpolated in a buffer of the model, not in the model: several characters drawn with the same
 *           model at different times. Cost: 3 multiplications per point, beside their transformation
 *  @remarks The lit polygons (jo_light in the MTL, see jo_3d_light()) get the normal of the nearest frame (one of 256
 *           directions). The point lights (jo_3d_point_lights_xxx) and the corner normals ("CNRM") are not animated
 *  @remarks Drawn with the polygon data of the model for this CPU (model->morph_draw): the tint (jo_3d_set_tint()) is
 *           applied, the environment map of the mesh (jo_3d_model_set_environment()) is not
 */
void                                        jo_3d_model_draw_morph(const jo_3d_model * const model, const int morph, const int time);

/** @brief The shape of a model at a time of a vertex animation, to mix with others on its mesh (model->mesh): see
 *  jo_3d_mix_mesh_shapes(). Several shapes in one file, with the same points: a vertex animation of one frame for each
 *  @param model Model with vertex animations
 *  @param morph Index of the vertex animation (see jo_3d_model_find_morph())
 *  @param time Time in ticks (1/60 s)
 *  @return The shape, JO_NULL if there is no such vertex animation or out of memory. Free it with jo_free()
 *  @remarks When a level loads, not at each frame. The normals of the polygons of the model are the ones of this shape after it
 */
jo_3d_mesh_shape                            *jo_3d_model_create_shape(const jo_3d_model * const model, const int morph, const int time);

/** @brief jo_3d_model_draw_morph() on the slave CPU (call it on the slave CPU: its own buffer, the master CPU can draw the
 *  same model at the same time)
 *  @param model Model
 *  @param morph Index of the vertex animation
 *  @param time Ticks (1/60 s) from the start of the animation
 *  @return false if the slave CPU can't draw more commands in this frame (see jo_3d_slave_mesh_draw())
 *  @remarks The tint of the slave CPU (jo_3d_slave_set_tint()) is not applied (its copies of the gouraud tables are the
 *           ones the master CPU prepared for the meshes it drew)
 */
bool                                        jo_3d_slave_model_draw_morph(const jo_3d_model * const model, const int morph, const int time);

/** @brief Direction of a normal of the vertex animations (the frames give the normal of each polygon as one byte)
 *  @param index 0 to JO_3D_MORPH_NORMALS - 1 (directions spread evenly on the sphere: a golden angle spiral, the same as
 *         jo_model.py)
 *  @param normal Unit vector (16.16 fixed)
 */
void                                        jo_3d_morph_normal(const int index, jo_pos3D_fixed * const normal);

/** @brief Move what the drawing of a model reads for each vertex, polygon and bone (its points, its polygons, their
 *  attributes, its bones and their groups) to the high work RAM, when it is in a slower memory (the low work RAM, a RAM
 *  cartridge)
 *  @param model Model loaded by jo_3d_load_model() (its data in the file: the copies replace them, the file stays)
 *  @return true if the model reads them in the high work RAM now (moved, or already there), false: not enough free high
 *          work RAM (the model is unchanged)
 *  @remarks For the models drawn in many copies at each frame (the characters of a crowd): the high work RAM is full after
 *           the rooms of a level, the characters loaded after them are read in the low work RAM. Measured (FPS demo, 9
 *           scientists in front of the camera): the slave CPU drew them in 23.8 ms, 20.7 ms with their models in the high
 *           work RAM
 *  @remarks jo_malloc() takes the high work RAM first: it is often full after the loading of a level. Keep some for this
 *           (jo_malloc() a block before the loading, jo_free() it just before this call)
 *  @remarks The animations stay in the file (only 2 keys are read per pose)
 */
bool                                        jo_3d_model_use_fast_memory(jo_3d_model * const model);

/** @brief jo_3d_model_draw() skips the models whose bounding sphere can't be seen (see jo_3d_model_is_seen())
 *  @param enabled true by default; false: every model is drawn (its vertices transformed, its polygons tested)
 *  @remarks A model out of the view costs the test of its sphere instead of all its vertices and polygons. The game that tests
 *           its models itself (jo_3d_is_sphere_visible()) gains nothing: drawn with jo_3d_mesh_draw(), its models are not tested
 */
void                                        jo_3d_set_model_culling(const bool enabled);

/** @brief Check if the bounding sphere of a model (see jo_3d_model) can be seen with the current matrix in the current
 *  window (see jo_3d_is_bounding_sphere_seen())
 *  @param model Model
 *  @return true if it may be seen, or if the culling is disabled (see jo_3d_set_model_culling())
 *  @remarks The sphere of the model in the pose of the OBJ: a pose or a vertex animation can go beyond it (test them with a
 *           bigger sphere: jo_3d_is_bounding_sphere_seen())
 */
bool                                        jo_3d_model_is_seen(const jo_3d_model * const model);

/** @brief The models created from now on get a copy of the vertex indexes of their polygons (see
 *  jo_3d_set_polygon_indexes()): 8 bytes per polygon, fewer cache misses for the polygons drawn often (the track of a
 *  racing game, the rooms of a level)
 *  @param enabled false by default (the memory); a model that doesn't get it (out of memory) reads the indexes of its
 *         polygons, as before
 */
void                                        jo_3d_set_model_polygon_indexes(const bool enabled);

/** @brief Draw a model with the current matrix
 *  @param model Model
 *  @remarks A model with a skeleton is drawn in the pose of the OBJ (see jo_3d_model_draw_pose())
 *  @remarks Not drawn if its bounding sphere can't be seen (see jo_3d_set_model_culling())
 */
static  __jo_force_inline void              jo_3d_model_draw(const jo_3d_model * const model)
{
#ifdef JO_DEBUG
    if (model == JO_NULL)
    {
        jo_core_error("model is null");
        return;
    }
#endif
    if (!jo_3d_model_is_seen(model))
        return;
    if (model->bone_count > 0)
        jo_3d_model_draw_pose(model, JO_NULL, JO_NULL, JO_NULL);
    else
        jo_3d_mesh_draw(model->mesh);
}

/** @brief Make a model a shadow: its polygons do not appear, they darken the screens of the VDP2 under them
 *  @param model Model kept for the shadow (another one than the model displayed: jo_3d_load_model() again)
 *  @remarks See jo_3d_place_shadow_matrix(), and jo_vdp2_enable_shadow() for the screens that take the shadow
 */
void                                jo_3d_model_make_shadow(jo_3d_model * const model);

#endif /* !JO_COMPILE_WITH_3D_SUPPORT */

#ifdef __cplusplus
}
#endif

#endif /* !__JO_MODEL_H__ */

/*
** END OF FILE
*/
