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
/** @file bump.h
 *  @author Johannes Fetz
 *
 *  @brief Bump mapping of the 3D meshes: the relief of a texture lit by the light of jo_3d_light(), with its highlights,
 *  each frame, at the cost of its colors (not of its pixels)
 *
 *  A material (.JBM, made by jo_bump.py from an image of the colors and an image of the heights) is a texture whose
 *  pixels are 127 entries at most: a color and a normal each. Each polygon of the mesh gets a bank of the color RAM (64
 *  colors for 63 entries at most, else 128): jo_bump_mesh_light() writes the colors of each bank from the light seen by
 *  the polygon. A texture of 192 x 192 pixels costs the same as one of 8 x 8.
 *
 *  - jo_bump_load(): the material (its texture in the VRAM of the VDP1)
 *  - jo_bump_mesh_create(): a mesh with the material on all its polygons (a bank each: 4 polygons in a palette of 256
 *    colors with 63 entries, 2 with 127)
 *  - jo_bump_mesh_light(): each frame, after the translate and rotate of the object, before jo_3d_mesh_draw()
 *
 *  @code
 *  python3 ../../Compiler/COMMON/jo_bump.py stone_color.png stone_height.png cd/STONE.JBM
 *  @endcode
 *  @remarks The texture is mapped on each quad from its first vertex (top left) to the second (top right) and the last
 *  (bottom left): the relief follows these axes
 *  @remarks 320 and 352 pixels modes: the colors of the banks need the frame buffer of 16 bits
 */

#ifndef __JO_BUMP_H__
# define __JO_BUMP_H__

#ifdef __cplusplus
extern "C" {
#endif

#ifdef JO_COMPILE_WITH_3D_SUPPORT

/** @brief Entries of a material at most (a bank of 128 colors, its color 0 is transparent) */
# define JO_BUMP_MAX_ENTRIES                (127)
/** @brief Entries of a material in a bank of 64 colors (4 polygons in a palette instead of 2) */
# define JO_BUMP_SMALL_BANK_ENTRIES         (63)
/** @brief A unit normal of a material: 16384 */
# define JO_BUMP_NORMAL_ONE                 (16384)

/** @brief A material: a texture whose pixels are entries (a color and a normal) */
typedef struct
{
    int                 sprite_id;                              // The texture (pixels: 1 to count)
    int                 count;                                  // Entries
    int                 bank_colors;                            // Colors of the bank of a polygon: 64 or 128
    unsigned char       color[JO_BUMP_MAX_ENTRIES][3];          // Color of each entry (red, green, blue: 0 to 255)
    short               normal[JO_BUMP_MAX_ENTRIES][3];         // Normal of each entry (JO_BUMP_NORMAL_ONE: 1): along
                                                                // the texture to the right, down, out of the surface
}                       jo_bump_material;

/** @brief A mesh with a material */
typedef struct
{
    jo_3d_mesh                  *mesh;
    const jo_bump_material      *material;
    int                         first_palette;  // Palette of the first polygons (the next ones follow it)
    int                         palette_count;
    jo_fixed                    (*axes)[3][3];  // Each polygon: its axes in the object (to the right, down, out)
    jo_fixed                    (*centers)[3];  // Each polygon: its center in the object
    unsigned short              *colors;        // Each polygon: its colors (jo_bump_mesh_light()), written at the VBLANK
}                               jo_bump_mesh;

/** @brief Load a material (.JBM made by jo_bump.py)
 *  @param material Output
 *  @param sub_dir Sub directory (JO_ROOT_DIR)
 *  @param filename File name
 *  @return false if the file is missing or wrong, or the VRAM full
 */
#ifdef JO_COMPILE_WITH_FS_SUPPORT
bool            jo_bump_load(jo_bump_material * const material, const char * const sub_dir, const char * const filename);
#endif

/** @brief Load a material from the memory (see jo_bump_load())
 *  @param material Output
 *  @param data The file (kept by the caller, its texture copied in the VRAM)
 *  @param size Its size
 *  @return false if the data are wrong, or the VRAM full
 */
bool            jo_bump_load_from_memory(jo_bump_material * const material, const unsigned char * const data, const int size);

/** @brief The same material without relief (each normal out of the surface): to show the relief by comparison, or for
 *  an object far away (the same lighting of its faces)
 *  @param flat Output (it shares the texture of the material: free it once)
 *  @param material Material
 */
void            jo_bump_material_flatten(jo_bump_material * const flat, const jo_bump_material * const material);

/** @brief Put a material on all the polygons of a mesh (quads), each one with its bank of colors
 *  @param bump Output
 *  @param mesh Mesh (its points and polygons kept: the axes of each polygon are computed once)
 *  @param material Material (kept)
 *  @return false if the memory or the color RAM is full (a palette of 256 colors for 4 or 2 polygons: jo_create_palette())
 *  @remarks The polygons are not lit by jo_3d_set_mesh_light() any more: jo_bump_mesh_light() lights them
 */
bool            jo_bump_mesh_create(jo_bump_mesh * const bump, jo_3d_mesh * const mesh, const jo_bump_material * const material);

/** @brief Free the memory of a mesh with a material (the mesh and the material stay; its palettes: jo_palette_free_from())
 *  @param bump Mesh with a material
 */
void            jo_bump_mesh_free(jo_bump_mesh * const bump);

/** @brief Light a mesh with a material: the colors of the bank of each polygon, from the light of jo_3d_light() and the
 *  camera
 *  @param bump Mesh with a material
 *  @remarks After the translate and rotate of the object (the current matrix), before jo_3d_mesh_draw(). About 20
 *  multiplications per entry and per polygon (6 polygons of 127 entries: 1 ms)
 *  The colors are written in the color RAM at the next VBLANK (16 meshes in a frame at most, the next ones at once)
 */
void            jo_bump_mesh_light(const jo_bump_mesh * const bump);

/** @brief The light of the materials (for all of them)
 *  @param ambient The light everywhere, even in the shadow (0 to 255: 255 is the color of the material)
 *  @param diffuse The light that comes from jo_3d_light() (0 to 255)
 *  @param specular The highlights (0 to 255: 255 adds white)
 *  @param shininess Size of the highlights: 1 (wide) to 6 (small, a polished surface)
 *  @remarks By default: 64, 224, 96, 4
 */
void            jo_bump_set_light(const int ambient, const int diffuse, const int specular, const int shininess);

#endif

#ifdef __cplusplus
}
#endif

#endif /* !__JO_BUMP_H__ */

/*
** END OF FILE
*/
