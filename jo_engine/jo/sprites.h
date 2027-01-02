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
/** @file sprites.h
 *  @author Johannes Fetz
 *
 *  @brief Jo Engine Sprite definition and tools
 *  @bug No known bugs.
 */

#ifndef __JO_SPRITES_H__
# define __JO_SPRITES_H__

#ifdef __cplusplus
extern "C" {
#endif

/*
██╗███╗   ██╗████████╗███████╗██████╗ ███╗   ██╗ █████╗ ██╗
██║████╗  ██║╚══██╔══╝██╔════╝██╔══██╗████╗  ██║██╔══██╗██║
██║██╔██╗ ██║   ██║   █████╗  ██████╔╝██╔██╗ ██║███████║██║
██║██║╚██╗██║   ██║   ██╔══╝  ██╔══██╗██║╚██╗██║██╔══██║██║
██║██║ ╚████║   ██║   ███████╗██║  ██║██║ ╚████║██║  ██║███████╗
╚═╝╚═╝  ╚═══╝   ╚═╝   ╚══════╝╚═╝  ╚═╝╚═╝  ╚═══╝╚═╝  ╚═╝╚══════╝
▲ DO NOT USE THESE FUNCTIONS ▲
*/

/** @brief Current displayed sprite attribute (internal engine usage)
 *  @warning MC Hammer: don't touch this
 */
extern jo_sprite_attributes    __jo_sprite_attributes;
/** @brief (internal engine usage)
 *  @warning MC Hammer: don't touch this
 */
extern jo_texture_definition        __jo_sprite_def[JO_MAX_SPRITE];
/** @brief (internal engine usage)
 *  @warning MC Hammer: don't touch this
 */
extern jo_picture_definition   __jo_sprite_pic[JO_MAX_SPRITE];
/** @brief (internal engine usage)
 *  @warning MC Hammer: don't touch this
 */
extern unsigned short           __jo_sprite_lut[JO_MAX_SPRITE];
/** @brief (internal engine usage) The anchor of a sprite (see jo_sprite_set_anchor()): pixels from its top left corner */
typedef struct
{
    short                       x;
    short                       y;
}                               jo_sprite_anchor;
/** @brief (internal engine usage) The anchor of each sprite, allocated by the first jo_sprite_set_anchor() (JO_NULL: all
 *  at (0, 0))
 */
extern jo_sprite_anchor         *__jo_sprite_anchors;
/** @brief (internal engine usage)
 *  @warning MC Hammer: don't touch this
 */
void    jo_sprite_draw(const int sprite_id, const jo_pos3D * const pos, const bool centered_style_coordinates, const bool billboard);
/** @brief (internal engine usage)
 *  @warning MC Hammer: don't touch this
 */
void    jo_sprite_draw_rotate(const int sprite_id, const jo_pos3D * const pos, const int angle, const bool centered_style_coordinates, const bool billboard);
/** @brief Internal usage don't use it */
static  __jo_force_inline void	__internal_jo_sprite_set_position3D(const int x, const int y, const int z)
{
    extern jo_pos3D __jo_sprite_pos;
    __jo_sprite_pos.x = x;
    __jo_sprite_pos.y = y;
    __jo_sprite_pos.z = z;
}

/*
 █████╗ ██████╗ ██████╗     ██╗██████╗ ███████╗██████╗ ██╗      █████╗  ██████╗███████╗    ██╗███████╗██████╗ ███████╗███████╗
██╔══██╗██╔══██╗██╔══██╗   ██╔╝██╔══██╗██╔════╝██╔══██╗██║     ██╔══██╗██╔════╝██╔════╝   ██╔╝██╔════╝██╔══██╗██╔════╝██╔════╝
███████║██║  ██║██║  ██║  ██╔╝ ██████╔╝█████╗  ██████╔╝██║     ███████║██║     █████╗    ██╔╝ █████╗  ██████╔╝█████╗  █████╗
██╔══██║██║  ██║██║  ██║ ██╔╝  ██╔══██╗██╔══╝  ██╔═══╝ ██║     ██╔══██║██║     ██╔══╝   ██╔╝  ██╔══╝  ██╔══██╗██╔══╝  ██╔══╝
██║  ██║██████╔╝██████╔╝██╔╝   ██║  ██║███████╗██║     ███████╗██║  ██║╚██████╗███████╗██╔╝   ██║     ██║  ██║███████╗███████╗
╚═╝  ╚═╝╚═════╝ ╚═════╝ ╚═╝    ╚═╝  ╚═╝╚══════╝╚═╝     ╚══════╝╚═╝  ╚═╝ ╚═════╝╚══════╝╚═╝    ╚═╝     ╚═╝  ╚═╝╚══════╝╚══════╝
*/

/** @brief Get last Sprite Id
 *  @return Last Sprite Id
 */
int     jo_get_last_sprite_id(void);

#ifdef JO_DEBUG

/** @brief Check the id of a sprite given to a function of the engine (Internal usage, JO_DEBUG)
 *  @param SPRITE_ID Sprite id (negative: no sprite, not checked)
 *  @return true with the error (in the function that uses it) if it is not the id of a sprite added (or the one of a
 *  freed sprite): its texture was any data of the VRAM (a glitch)
 */
# define __JO_SPRITE_IS_MISSING(SPRITE_ID) \
    ((int)(SPRITE_ID) > jo_get_last_sprite_id() && \
     (jo_core_error("Sprite %d not added (last one: %d)", (int)(SPRITE_ID), jo_get_last_sprite_id()), true))

#endif

/** @brief Add a sprite
 *  @param img Pointer to a 15 bits image struct (the width a multiple of 8, up to 504; the height up to 255 to be drawn
 *  whole: the VDP1 takes no more)
 *  @return Sprite Id or -1 if failed
 */
int		jo_sprite_add(const jo_img * const img);

/** @brief Add a sprite from its pixels (jo_sprite_add() without the image struct: a texture in an array of the program)
 *  @param pixels RGB pixels (JO_COLOR_Transparent: transparent), copied into the VRAM
 *  @param width Width (multiple of 8)
 *  @param height Height
 *  @return Sprite Id or -1 if failed
 */
static  __jo_force_inline int   jo_sprite_add_rgb(const jo_color * const pixels, const unsigned short width, const unsigned short height)
{
    jo_img                      img;

    img.width = width;
    img.height = height;
    img.data = (jo_color *)pixels;
    return (jo_sprite_add(&img));
}

/*
** Soft sprites: a picture with its own transparency for each pixel (smoke, clouds, light, a shadow with soft edges)
**
** Each pixel has a color of a palette and one of 8 transparencies: the VDP2 mixes it with the screens behind it when it displays
** the image. No cost for the VDP1 (it writes the pixels as they are), smooth edges without a grid of points. A soft sprite is mixed
** with the screens of the VDP2, not with the sprites under it: it takes their place.
** The pictures are made by Compiler/COMMON/jo_soft.py (a PNG with its alpha).
*/

/** @brief The transparency of a pixel of a soft sprite: 1 (a little transparent) to 7 (almost not seen), 0 is opaque */
# define JO_SPRITE_SOFT_LEVELS              (8)

/** @brief A pixel of a soft sprite: its transparency and its color (0: nothing is drawn) */
# define JO_SPRITE_SOFT_PIXEL(LEVEL, COLOR) ((unsigned short)(((LEVEL) << 11) | (COLOR)))

/** @brief The VDP2 mixes the soft sprites with the screens behind them
 *  @remarks Once, before the first image with a soft sprite. The other sprites stay opaque. It uses the 8 blend ratios of the sprites (see
 *  jo_vdp2_set_sprite_fine_blend()): not with the additive sprites or the glows, not in the 640 and 704 pixels modes
 */
void    jo_sprite_enable_soft(void);

/** @brief Add a soft sprite from its pixels
 *  @param pixels Pixels (JO_SPRITE_SOFT_PIXEL()): the palette is written in them
 *  @param width Width (multiple of 8)
 *  @param height Height (up to 255)
 *  @param palette_id Id of its palette
 *  @return Sprite Id or -1 if failed
 */
int     jo_sprite_add_soft(unsigned short * const pixels, const unsigned short width, const unsigned short height, const int palette_id);

#ifdef JO_COMPILE_WITH_FS_SUPPORT

/** @brief Load a soft sprite made by jo_soft.py
 *  @param filename File (8.3)
 *  @param palette Its palette, made by the call when its data is JO_NULL
 *  @return Sprite Id or -1 if failed
 *  @remarks Its size: jo_sprite_get_width(), jo_sprite_get_height()
 */
int     jo_sprite_load_soft(const char * const filename, jo_palette * const palette);

#endif /* !JO_COMPILE_WITH_FS_SUPPORT */

#ifdef JO_COMPILE_WITH_FS_SUPPORT

/*
** Lit sprites: an object that turns, with a light by pixel
**
** The pixels of the pictures are not colors: each one is a direction of the surface (2047 of them) and how much light goes in its hollows. The
** game lights the 2047 directions (jo_lit_sprite_light()), not the pixels: all the pixels that look the same way have their light, their shine
** and their reflections, whatever the size and the number of the sprites. The edges are soft.
** The files are made by Compiler/COMMON/jo_normals.py.
*/

/** @brief Lights that move, at most */
# define JO_LIT_SPRITE_LIGHTS               (3)
# define JO_LIT_SPRITE_POWERS               (64)

/** @brief A material of the file: what is still in its light (the place around it, reflected) is already in its colors */
typedef struct
{
    char                name[8];
    /** @brief What the lights that move add (0 to 255 and more, red, green, blue): on what faces them, the shine */
    short               diffuse[3];
    short               shine[3];
    int                 unused;
    unsigned char       powers[JO_LIT_SPRITE_POWERS];
    /** @brief Red, green, blue (0 to 255) and a free byte for each direction */
    unsigned char       colors[2048][4];
}                       jo_lit_sprite_material;

/** @brief A light that moves */
typedef struct
{
    /** @brief The direction of the light from the object (16.16, any length): to the right, up, to the eye */
    jo_fixed            x;
    jo_fixed            y;
    jo_fixed            z;
    /** @brief Its light (0 to 256) */
    short               red;
    short               green;
    short               blue;
}                       jo_lit_sprite_light_source;

/** @brief An object seen from many sides */
typedef struct
{
    int                             width;
    int                             height;
    int                             views;
    int                             materials;
    /** @brief The sprite of the view (jo_lit_sprite_show()): any function that draws a sprite */
    int                             sprite;
    /** @brief (internal) */
    unsigned char                   *header;
    /** @brief The turn that all the views make (65536: a whole turn) */
    int                             turn;
    const signed char               (*directions)[4];
    const jo_lit_sprite_material    *material;
    unsigned char                   **pixels;
    unsigned short                  *buffer;
    jo_color                        *tables;
    int                             sprites[3];
    int                             view;
    int                             table;
    int                             count;
    int                             facing[JO_LIT_SPRITE_LIGHTS][3];
    int                             middle[JO_LIT_SPRITE_LIGHTS][3];
    int                             light[JO_LIT_SPRITE_LIGHTS][3];
    int                             shine[JO_LIT_SPRITE_LIGHTS][3];
    jo_core_split                   split;
}                                   jo_lit_sprite;

/** @brief Load an object
 *  @param sprite Object. Loaded before: its memory is used again
 *  @param filename File (8.3)
 *  @return false if the file is not found or if there is no memory
 *  @remarks All the colors of the VDP2 are taken: the other sprites are in RGB, no jo_printf(). It calls jo_sprite_enable_soft()
 */
bool    jo_lit_sprite_load(jo_lit_sprite * const sprite, const char * const filename);

/** @brief Free the memory of an object (not its sprites: the next object loaded in it takes them) */
void    jo_lit_sprite_free(jo_lit_sprite * const sprite);

/** @brief Choose the side seen
 *  @param sprite Object
 *  @param angle Its turn around its vertical axis
 *  @return Its sprite for the frame
 */
int     jo_lit_sprite_show(jo_lit_sprite * const sprite, const jo_angle angle);

/** @brief Light the object for the frame (the work of the 2 CPUs)
 *  @param sprite Object
 *  @param material 0 to sprite->materials - 1
 *  @param lights Lights that move
 *  @param count Up to JO_LIT_SPRITE_LIGHTS
 */
void    jo_lit_sprite_light(jo_lit_sprite * const sprite, const int material, const jo_lit_sprite_light_source * const lights, const int count);

#endif /* !JO_COMPILE_WITH_FS_SUPPORT */

/** @brief Add a 8 bits sprite
 *  @param img Pointer to a 8 bits bits image struct
 *  @return Sprite Id or -1 if failed
 *  @warning 255 colors maximum not 256 !
 */
int     jo_sprite_add_8bits_image(const jo_img_8bits * const img);

/** @brief Add a 16 colors texture with its color lookup table: 4 bits per pixel (4 times less VRAM than an RGB texture),
 *  drawn like an RGB texture (the colors of the table are RGB: gouraud shading, half transparency, lights)
 *  @param pixels 2 pixels per byte (the left pixel in the high bits), the color 0 is transparent
 *  @param width Width (multiple of 8)
 *  @param height Height
 *  @param lut The 16 colors (RGB 555 of the Saturn, the color 0 is not used: transparent). An entry without its MSB is a
 *  color code of a palette (jo_palette_color()): the pixel has the color of the color RAM (opaque over a see-through bottom,
 *  see jo_vdp2_blend_rgb_sprites_only(); its bits 12-11: the blend ratio, see jo_vdp2_set_sprite_blend_ratios())
 *  @return Sprite Id or -1 if failed
 *  @remarks The table is kept in the VRAM just before the pixels, in the place of the texture (no sprite of its own), see
 *  jo_sprite_get_lut(). The textures of a level: jo_level_add_textures16()
 */
int     jo_sprite_add_4bits_lut(const unsigned char * const pixels, const unsigned short width, const unsigned short height,
                                const jo_color * const lut);

/** @brief Add a color lookup table alone in the VDP1 VRAM: other colors for a 16 colors texture (jo_sprite_set_lut()), the colors of a
 *  mirror for each object (jo_3d_share_mesh_environment_mirror())
 *  @param colors The 16 colors (see jo_sprite_add_4bits_lut()), to write again at any time in the table returned
 *  @return The table in the VRAM, JO_NULL if failed
 *  @remarks It takes a sprite (64 bytes of VRAM), the last one added: freed like the other ones (jo_sprite_free_from())
 */
jo_color                        *jo_sprite_add_lut(const jo_color * const colors);

/** @brief Add the shape of something as a sprite of one color
 *  @param pixels 2 pixels per byte (the left pixel in the high bits): 1 in the shape, 0 out of it
 *  @param width Width (multiple of 8)
 *  @param height Height
 *  @param color 0: a mask, the sprites under it are erased and the screens of the VDP2 are seen again (a column of a picture of the VDP2 that hides a
 *  character to the pixel: the mask drawn over him, at its own depth). JO_VDP2_SHADOW_COLOR: a shadow on the screens (jo_vdp2_enable_shadow()).
 *  Or an RGB color
 *  @return Sprite Id or -1 if failed
 */
int     jo_sprite_add_shape(const unsigned char * const pixels, const unsigned short width, const unsigned short height, const jo_color color);

/** @brief Add an RGB image of 14 colors at most (the index 15 is the end code of the VDP1) as a 16 colors texture with its color lookup table (see
 *  jo_sprite_add_4bits_lut()): the same pixels for 4 times less VRAM (a grey detail texture tinted by the gouraud shading
 *  has a few levels of grey)
 *  @param img Image (RGB, the width a multiple of 8, JO_COLOR_Transparent: transparent)
 *  @return Sprite Id, -1 if the image has more than 14 colors (add it with jo_sprite_add()) or if failed
 */
int     jo_sprite_add_image_4bits_lut(const jo_img * const img);

/** @brief Add a 16 colors sprite in color bank mode: 4 bits per pixel, its colors are a sub-palette of 16 colors of the
 *  color RAM chosen when it is drawn (jo_sprite_set_palette_4bits()): the same pixels in other colors (a second player,
 *  the enemies of another rank, a flash when hit) and the colors animated by writing the color RAM, without a copy of the
 *  pixels nor a table in the VRAM
 *  @param img Image: 2 pixels per byte (the left pixel in the high bits), the width a multiple of 8
 *  @return Sprite Id, -1 if failed (the width not a multiple of 8, the VRAM full)
 *  @remarks The pixel 0 is transparent, the pixels 1 to 15 have the colors 1 to 15 of the sub-palette (the end codes of
 *  the VDP1 are disabled: the pixel 15 is a color). The pixels are palette codes for the VDP2: the VDP1 doesn't compute
 *  their colors (no gouraud shading, no half transparency of the VDP1: drawn as they are; the shadow and the screen doors
 *  work). The colors: jo_palette_set_subpalette(). In 3D, a polygon textured by it (jo_3d_set_mesh_polygon_texture()) takes
 *  the sub-palette chosen when it is textured, see also jo_3d_set_mesh_polygon_texture_bank(). A 16 colors sprite with a
 *  table (jo_sprite_add_4bits_lut()) is drawn in color bank mode when its table is removed (jo_sprite_set_lut() with
 *  JO_NULL)
 */
int     jo_sprite_add_4bits_image(const jo_img_4bits * const img);

/** @brief Replace a sprite
 *  @param img Pointer to a image struct
 *  @param sprite_id Sprite ID to replace
 *  @return sprite_id
 */
int     jo_sprite_replace(const jo_img * const img, const int sprite_id);

/** @brief Replace the pixels of a 16 colors sprite (jo_sprite_add_4bits_image() or jo_sprite_add_4bits_lut(): its table
 *  is kept)
 *  @param img Image of the same size: 2 pixels per byte (the left pixel in the high bits)
 *  @param sprite_id Sprite Id
 *  @return sprite_id
 */
int     jo_sprite_replace_4bits_image(const jo_img_4bits * const img, const int sprite_id);

/** @brief Replace the pixels of a 256 colors sprite (jo_sprite_add_8bits_image())
 *  @param img Image of the same size
 *  @param sprite_id Sprite Id
 *  @return sprite_id
 */
int     jo_sprite_replace_8bits_image(const jo_img_8bits * const img, const int sprite_id);

/** @brief Write the VDP1 end codes after the last visible pixel of each line of a sprite (RGB, 16 colors and 256 colors
 *  sprites)
 *  @param sprite_id Sprite Id
 *  @return false if the sprite doesn't exist, or if its picture uses the end code as a color (16 and 256 colors: nothing
 *  written, the sprite is drawn as before)
 *  @remarks The VDP1 stops drawing a line of a sprite after 2 end codes: the transparent pixels at the right of
 *  the lines (and the transparent lines) are not drawn, the sprite is drawn faster. Useful for the sprites with many
 *  transparent pixels (plants, clouds, smoke, the letters of a font: a third of their pixels). The VDP1 draws all the
 *  pixels of a sprite flipped horizontally (it reads the lines from their end). Call it before jo_3d_set_texture_mipmaps()
 *  and before the sprite is the texture of a mesh
 *  @warning The end code of the RGB sprites is the color 0x7FFF (white without the MSB): not used by the images. The end
 *  code of the 16 colors sprites is the color 15, of the 256 colors sprites the color 255 (JO_VDP1_4BITS_END_CODE,
 *  JO_VDP1_8BITS_END_CODE): a picture that uses it gets no end code
 */
bool    jo_sprite_add_end_codes(const int sprite_id);

/** @brief Free all sprites from the given sprite_id
 *  @param sprite_id Sprite ID to replace
 *  @warning Don't use freed sprites after this call or the game may crash unexpectedly
 */
void    jo_sprite_free_from(const int sprite_id);

/** @brief Free all sprites
 *  @warning Don't use any sprites after this call or the game may crash unexpectedly
 */
static  __jo_force_inline void	jo_sprite_free_all(void)
{
    jo_sprite_free_from(0);
}

# ifdef JO_COMPILE_WITH_SPRITE_HASHTABLE
/** @brief Retrieve the Sprite Id from filename based on the four first character in the filename
 *  @param filename Filename (upper case and shorter as possible like "A.TEX")
 *  @warning Slow, use carefully
 *  @return Sprite Id of the first image or -1 if not found
 */
int		jo_sprite_name2id(const char *const filename);
#endif

/*
████████╗██████╗  █████╗ ███╗   ██╗███████╗██████╗  █████╗ ██████╗ ███████╗███╗   ██╗ ██████╗██╗   ██╗
╚══██╔══╝██╔══██╗██╔══██╗████╗  ██║██╔════╝██╔══██╗██╔══██╗██╔══██╗██╔════╝████╗  ██║██╔════╝╚██╗ ██╔╝
   ██║   ██████╔╝███████║██╔██╗ ██║███████╗██████╔╝███████║██████╔╝█████╗  ██╔██╗ ██║██║      ╚████╔╝
   ██║   ██╔══██╗██╔══██║██║╚██╗██║╚════██║██╔═══╝ ██╔══██║██╔══██╗██╔══╝  ██║╚██╗██║██║       ╚██╔╝
   ██║   ██║  ██║██║  ██║██║ ╚████║███████║██║     ██║  ██║██║  ██║███████╗██║ ╚████║╚██████╗   ██║
   ╚═╝   ╚═╝  ╚═╝╚═╝  ╚═╝╚═╝  ╚═══╝╚══════╝╚═╝     ╚═╝  ╚═╝╚═╝  ╚═╝╚══════╝╚═╝  ╚═══╝ ╚═════╝   ╚═╝
*/

/*
** Screen doors filter (old school transparency)
*/

/** @brief Activate screen doors filter for every sprite displayed after this call
 */
static  __jo_force_inline void	jo_sprite_enable_screen_doors_filter(void)
{
    JO_ADD_FLAG(__jo_sprite_attributes.effect, 0x100);
}

/** @brief Disable screen doors filter for every sprite displayed after this call
 */
static  __jo_force_inline void	jo_sprite_disable_screen_doors_filter(void)
{
    JO_REMOVE_FLAG(__jo_sprite_attributes.effect, 0x100);
}

/*
** Half transparency
*/

/** @brief Activate half transparency for every sprite displayed after this call
 *  @remarks The VDP1 mixes RGB colors only: a palette pixel (a 16 colors table holding palette color codes, a palette
 *  sprite) is mixed as a number with the pixel under it, a mess of colors. Its table in RGB colors for a half transparent
 *  sprite
 */
static  __jo_force_inline void	jo_sprite_enable_half_transparency(void)
{
    // (the color calculation mode of the VDP1: 3, or 7 with the gouraud shading)
    __jo_sprite_attributes.effect = (__jo_sprite_attributes.effect & ~0x3) | 0x3;
}

/** @brief Disable half transparency for every sprite displayed after this call
 */
static  __jo_force_inline void	jo_sprite_disable_half_transparency(void)
{
    if ((__jo_sprite_attributes.effect & 0x3) == 0x3)
        __jo_sprite_attributes.effect &= ~0x3;
}

/*
███████╗██╗  ██╗ █████╗ ██████╗  ██████╗ ██╗    ██╗
██╔════╝██║  ██║██╔══██╗██╔══██╗██╔═══██╗██║    ██║
███████╗███████║███████║██║  ██║██║   ██║██║ █╗ ██║
╚════██║██╔══██║██╔══██║██║  ██║██║   ██║██║███╗██║
███████║██║  ██║██║  ██║██████╔╝╚██████╔╝╚███╔███╔╝
╚══════╝╚═╝  ╚═╝╚═╝  ╚═╝╚═════╝  ╚═════╝  ╚══╝╚══╝
*/

/** @brief Activate shadow filter for every sprite displayed after this call
 */
static  __jo_force_inline void	jo_sprite_enable_shadow_filter(void)
{
    // (the mode 1 of the VDP1: no gouraud shading with it)
    __jo_sprite_attributes.effect = (__jo_sprite_attributes.effect & ~0x7) | 0x1;
}

/** @brief Disable shadow filter for every sprite displayed after this call
 */
static  __jo_force_inline void	jo_sprite_disable_shadow_filter(void)
{
    if ((__jo_sprite_attributes.effect & 0x7) == 0x1)
        __jo_sprite_attributes.effect &= ~0x7;
}

/*
** Dark filter
*/

/** @brief Activate dark filter for every sprite displayed after this call
 */
static  __jo_force_inline void	jo_sprite_enable_dark_filter(void)
{
    // (the mode 2 of the VDP1, half luminance: 6 with the gouraud shading)
    __jo_sprite_attributes.effect = (__jo_sprite_attributes.effect & ~0x3) | 0x2;
}

/** @brief Disable dark filter for every sprite displayed after this call
 */
static  __jo_force_inline void	jo_sprite_disable_dark_filter(void)
{
    if ((__jo_sprite_attributes.effect & 0x3) == 0x2)
        __jo_sprite_attributes.effect &= ~0x3;
}

/*
 ██████╗  ██████╗ ██╗   ██╗██████╗  █████╗ ██╗   ██╗██████╗     ███████╗██╗  ██╗ █████╗ ██████╗ ██╗███╗   ██╗ ██████╗
██╔════╝ ██╔═══██╗██║   ██║██╔══██╗██╔══██╗██║   ██║██╔══██╗    ██╔════╝██║  ██║██╔══██╗██╔══██╗██║████╗  ██║██╔════╝
██║  ███╗██║   ██║██║   ██║██████╔╝███████║██║   ██║██║  ██║    ███████╗███████║███████║██║  ██║██║██╔██╗ ██║██║  ███╗
██║   ██║██║   ██║██║   ██║██╔══██╗██╔══██║██║   ██║██║  ██║    ╚════██║██╔══██║██╔══██║██║  ██║██║██║╚██╗██║██║   ██║
╚██████╔╝╚██████╔╝╚██████╔╝██║  ██║██║  ██║╚██████╔╝██████╔╝    ███████║██║  ██║██║  ██║██████╔╝██║██║ ╚████║╚██████╔╝
 ╚═════╝  ╚═════╝  ╚═════╝ ╚═╝  ╚═╝╚═╝  ╚═╝ ╚═════╝ ╚═════╝     ╚══════╝╚═╝  ╚═╝╚═╝  ╚═╝╚═════╝ ╚═╝╚═╝  ╚═══╝ ╚═════╝
*/

/** @brief Value used to keep the original color for jo_set_gouraud_shading_colors() */
# define JO_NO_GOURAUD_COLOR            (0xc210)

/** @brief Change Gouraud Shading colors (a new table for the sprites displayed after this call with
 *  jo_sprite_enable_gouraud_shading(): up to 32 tables per frame, the last one is reused after them)
 *  @param topleft_color Top left corner color in sprite
 *  @param topright_color Top right corner color in sprite
 *  @param bottomright_color bottom right corner color in sprite
 *  @param bottomleft_color bottom left corner color in sprite
 */
void	jo_set_gouraud_shading_colors(const jo_color topleft_color,
                                      const jo_color topright_color,
                                      const jo_color bottomright_color,
                                      const jo_color bottomleft_color);

/** @brief Activate Gouraud Shading for every sprite displayed after this call
 */
static  __jo_force_inline void	jo_sprite_enable_gouraud_shading(void)
{
    // (no shadow with it: 5 is prohibited)
    if ((__jo_sprite_attributes.effect & 0x7) == 0x1)
        __jo_sprite_attributes.effect &= ~0x7;
    __jo_sprite_attributes.effect |= 0x4;
}

/** @brief Disable Gouraud Shading for every sprite displayed after this call
 */
static  __jo_force_inline void	jo_sprite_disable_gouraud_shading(void)
{
    JO_REMOVE_FLAG(__jo_sprite_attributes.effect, 0x4);
}

/** @brief Gouraud table of the sprites displayed after this call with jo_sprite_enable_gouraud_shading() (instead of the last
 *  table of jo_set_gouraud_shading_colors(): the tables given by jo_3d_add_gouraud_tables() are kept from a frame to the next)
 *  @param table Address / 8 of the table (see jo_3d_add_gouraud_tables()), 0: the last table of jo_set_gouraud_shading_colors()
 */
static  __jo_force_inline void	jo_sprite_set_gouraud_table(const unsigned short table)
{
    __jo_sprite_attributes.gouraud_shading_index = table;
}

/** @brief Default brightness for jo_set_gouraud_shading_brightness() */
# define JO_DEFAULT_BRIGHTNESS      (16)

/** @brief Maximum brightness value for jo_set_gouraud_shading_brightness() */
# define JO_MAX_BRIGHTNESS          (31)

/** @brief Change Gouraud Shading brightness
 *  @param brightness Brightness from 0 to 31
 */
void     jo_set_gouraud_shading_brightness(const unsigned char brightness);

/*
██╗  ██╗ ██████╗ ██████╗ ██╗███████╗    ██╗██╗   ██╗███████╗██████╗ ████████╗    ███████╗██╗     ██╗██████╗
██║  ██║██╔═══██╗██╔══██╗██║╚══███╔╝   ██╔╝██║   ██║██╔════╝██╔══██╗╚══██╔══╝    ██╔════╝██║     ██║██╔══██╗
███████║██║   ██║██████╔╝██║  ███╔╝   ██╔╝ ██║   ██║█████╗  ██████╔╝   ██║       █████╗  ██║     ██║██████╔╝
██╔══██║██║   ██║██╔══██╗██║ ███╔╝   ██╔╝  ╚██╗ ██╔╝██╔══╝  ██╔══██╗   ██║       ██╔══╝  ██║     ██║██╔═══╝
██║  ██║╚██████╔╝██║  ██║██║███████╗██╔╝    ╚████╔╝ ███████╗██║  ██║   ██║       ██║     ███████╗██║██║
╚═╝  ╚═╝ ╚═════╝ ╚═╝  ╚═╝╚═╝╚══════╝╚═╝      ╚═══╝  ╚══════╝╚═╝  ╚═╝   ╚═╝       ╚═╝     ╚══════╝╚═╝╚═╝
*/

/** @brief Activate vertical flip for every sprite displayed after this call
 */
static  __jo_force_inline void	jo_sprite_enable_vertical_flip(void)
{
    JO_ADD_FLAG(__jo_sprite_attributes.direction, 0x20);
}

/** @brief Disable vertical flip for every sprite displayed after this call
 */
static  __jo_force_inline void	jo_sprite_disable_vertical_flip(void)
{
    JO_REMOVE_FLAG(__jo_sprite_attributes.direction, 0x20);
}

/** @brief Activate horizontal flip for every sprite displayed after this call */
static  __jo_force_inline void	jo_sprite_enable_horizontal_flip(void)
{
    JO_ADD_FLAG(__jo_sprite_attributes.direction, 0x10);
}

/** @brief Disable horizontal flip for every sprite displayed after this call
 */
static  __jo_force_inline void	jo_sprite_disable_horizontal_flip(void)
{
    JO_REMOVE_FLAG(__jo_sprite_attributes.direction, 0x10);
}

/** @brief High speed shrink for every sprite displayed after this call (off by default)
 *  @remarks A sprite drawn smaller than it is (jo_sprite_change_sprite_scale_fixed(), jo_sprite_draw_anchored_scaled_fixed()):
 *  the VDP1 reads every other pixel of a line (the even ones) instead of all of them, the line takes about half the time
 *  on a console. No change for the sprites drawn at their size or bigger. The cost: a detail of one pixel (a thin line, a
 *  small text) can flicker or vanish when the sprite shrinks (see jo_3d_set_high_speed_shrink()). The standing sprites of
 *  the 3D (jo_3d_draw_standing_sprite()) follow this setting too. Guide: \ref performance_guide
 *  @remarks Mednafen draws the picture of the high speed shrink but not its gain: measure on a console
 */
static  __jo_force_inline void	jo_sprite_enable_high_speed_shrink(void)
{
    JO_ADD_FLAG(__jo_sprite_attributes.effect, JO_VDP1_HIGH_SPEED_SHRINK);
}

/** @brief Disable high speed shrink for every sprite displayed after this call
 */
static  __jo_force_inline void	jo_sprite_disable_high_speed_shrink(void)
{
    JO_REMOVE_FLAG(__jo_sprite_attributes.effect, JO_VDP1_HIGH_SPEED_SHRINK);
}

/*
███████╗ ██████╗ █████╗ ██╗     ███████╗
██╔════╝██╔════╝██╔══██╗██║     ██╔════╝
███████╗██║     ███████║██║     █████╗
╚════██║██║     ██╔══██║██║     ██╔══╝
███████║╚██████╗██║  ██║███████╗███████╗
╚══════╝ ╚═════╝╚═╝  ╚═╝╚══════╝╚══════╝
*/

/** @brief Value used to keep the original scale (1.0 in jo_fixed)
 *  @remarks Sprites without scale and rotation are drawn pixel perfect with the VDP1 normal sprite command
 */
# define JO_NO_ZOOM             (65536)

/** @brief Change scale for every sprite displayed after this call using fixed number
 *  @param scale Sprite scale (both axes)
 */
static  __jo_force_inline void	jo_sprite_change_sprite_scale_fixed(const jo_fixed scale)
{
    __jo_sprite_attributes.fixed_scale_x = scale;
    __jo_sprite_attributes.fixed_scale_y = scale;
}

/** @brief Change scale for every sprite displayed after this call
 *  @param scale Sprite scale
 *  @remarks A constant is converted by the compiler; a computed scale: prefer jo_sprite_change_sprite_scale_fixed()
 */
static  __jo_force_inline void	jo_sprite_change_sprite_scale(const float scale)
{
    jo_sprite_change_sprite_scale_fixed(jo_float2fixed(scale));
}

/** @brief Change scale for every sprite displayed after this call
 *  @param scale_x Horizontal sprite scale
 *  @param scale_y Vertical sprite scale
 */
static  __jo_force_inline void	jo_sprite_change_sprite_scale_xy(const float scale_x, const float scale_y)
{
    __jo_sprite_attributes.fixed_scale_x = jo_float2fixed(scale_x);
    __jo_sprite_attributes.fixed_scale_y = jo_float2fixed(scale_y);
}

/** @brief Change scale for every sprite displayed after this call using fixed number
 *  @param scale_x Horizontal sprite scale
 *  @param scale_y Vertical sprite scale
 */
static  __jo_force_inline void	jo_sprite_change_sprite_scale_xy_fixed(const jo_fixed scale_x, const jo_fixed scale_y)
{
    __jo_sprite_attributes.fixed_scale_x = scale_x;
    __jo_sprite_attributes.fixed_scale_y = scale_y;
}

/** @brief Restore default scale for every sprite displayed after this call
 */
static  __jo_force_inline void	jo_sprite_restore_sprite_scale(void)
{
    __jo_sprite_attributes.fixed_scale_x = JO_NO_ZOOM;
    __jo_sprite_attributes.fixed_scale_y = JO_NO_ZOOM;
}

/*
██████╗ ██████╗  █████╗ ██╗    ██╗
██╔══██╗██╔══██╗██╔══██╗██║    ██║
██║  ██║██████╔╝███████║██║ █╗ ██║
██║  ██║██╔══██╗██╔══██║██║███╗██║
██████╔╝██║  ██║██║  ██║╚███╔███╔╝
╚═════╝ ╚═╝  ╚═╝╚═╝  ╚═╝ ╚══╝╚══╝
*/

/** @brief Change palette for every 8 bits sprite displayed after this call
 *  @param palette_id Palette id from jo_create_palette()
 */
static  __jo_force_inline void	jo_sprite_set_palette(int palette_id)
{
#ifdef JO_DEBUG
    if (__JO_INDEX_IS_WRONG(palette_id, JO_PALETTE_MAX, "palette id"))
        return;
#endif
    __jo_sprite_attributes.color_table_index = JO_MULT_BY_256(palette_id);
}

/** @brief Change palette for every 8 bits sprite displayed after this call: their light is added to the image under them
 *  (see jo_enable_additive_sprites())
 *  @param palette_id Palette id from jo_create_palette()
 */
static  __jo_force_inline void	jo_sprite_set_additive_palette(int palette_id)
{
#ifdef JO_DEBUG
    if (__JO_INDEX_IS_WRONG(palette_id, JO_PALETTE_MAX, "palette id"))
        return;
#endif
    // (bits 14 and 13: the priority register 3 of the sprites, see JO_VDP2_ADDITIVE_SPRITE_BANK in jo/vdp2.h)
    __jo_sprite_attributes.color_table_index = JO_MULT_BY_256(palette_id) | 0x6000;
}

/** @brief Choose the sub-palette of 16 colors of every 16 colors sprite in color bank mode (jo_sprite_add_4bits_image())
 *  displayed after this call
 *  @param palette_id Palette id from jo_create_palette()
 *  @param subpalette_id Sub-palette (0 to JO_PALETTE_SUBPALETTES - 1): the colors 16 x subpalette_id to
 *  16 x subpalette_id + 15 of the palette, written by jo_palette_set_subpalette()
 *  @remarks The palette of the 8 bits sprites drawn after this call too (the same register: jo_sprite_set_palette() before
 *  them)
 */
static  __jo_force_inline void	jo_sprite_set_palette_4bits(const int palette_id, const int subpalette_id)
{
#ifdef JO_DEBUG
    if (__JO_INDEX_IS_WRONG(palette_id, JO_PALETTE_MAX, "palette id") ||
        __JO_INDEX_IS_WRONG(subpalette_id, JO_PALETTE_SUBPALETTES, "sub-palette id"))
        return;
#endif
    __jo_sprite_attributes.color_table_index = JO_MULT_BY_256(palette_id) + JO_MULT_BY_16(subpalette_id);
}

/** @brief Choose the color code of every palette sprite (16 colors in color bank mode, 256 colors) displayed after this
 *  call, with the bits above the color that the sprite type of the VDP2 reads: their priority register
 *  (jo_vdp2_set_sprite_priorities(): bits 14 and 13 in the sprite type 3), their blend ratio
 *  @param code jo_palette_color(palette, JO_MULT_BY_16(subpalette_id)) for a 16 colors sprite, jo_palette_color(palette, 0)
 *  for a 256 colors sprite, plus those bits
 *  @remarks jo_sprite_set_palette_4bits() and jo_sprite_set_palette() without the bits
 */
static  __jo_force_inline void	jo_sprite_set_palette_code(const unsigned short code)
{
    __jo_sprite_attributes.color_table_index = code;
}

/** @brief Draw a sprite of the current sprite attributes without rotation (internal usage: see jo_sprite_draw3D())
 *  @param sprite_id Sprite Id
 *  @param x Horizontal position of its center from the center of the screen
 *  @param y Vertical position of its center from the center of the screen
 *  @param z Z index (depth)
 */
void        __jo_vdp1_draw_sprite3D(const int sprite_id, const int x, const int y, const int z);

/** @brief Draw a sprite of the current sprite attributes without rotation (internal usage: see jo_sprite_draw3D2())
 *  @param sprite_id Sprite Id
 *  @param x Horizontal position of its top left corner from the top left of the screen
 *  @param y Vertical position of its top left corner from the top left of the screen
 *  @param z Z index (depth)
 */
void        __jo_vdp1_draw_sprite3D2(const int sprite_id, const int x, const int y, const int z);

/** @brief Draw a rotated sprite of the current sprite attributes (internal usage: see jo_sprite_draw3D_and_rotate(), the
 *  same command as jo_sprite_draw_rotate(), the position in registers)
 *  @param sprite_id Sprite Id
 *  @param x Horizontal position of its center from the center of the screen
 *  @param y Vertical position of its center from the center of the screen
 *  @param z Z index (depth)
 *  @param angle Angle (degrees)
 */
void        __jo_vdp1_draw_sprite3D_rotated(const int sprite_id, const int x, const int y, const int z, const int angle);

/** @brief Draw a rotated sprite of the current sprite attributes (internal usage: see jo_sprite_draw3D_and_rotate2())
 *  @param sprite_id Sprite Id
 *  @param x Horizontal position of its top left corner from the top left of the screen
 *  @param y Vertical position of its top left corner from the top left of the screen
 *  @param z Z index (depth)
 *  @param angle Angle (degrees)
 */
void        __jo_vdp1_draw_sprite3D2_rotated(const int sprite_id, const int x, const int y, const int z, const int angle);

/** @brief Display a sprite in 3 dimensional space
 *  @param sprite_id Sprite Id
 *  @param x Horizontal position from the center of the screen
 *  @param y Vertical position from the center of the screen
 *  @param z Z index (depth)
 *  @param angle Angle (Z axe)
 */
static  __jo_force_inline void	jo_sprite_draw3D_and_rotate(const int sprite_id, const int x, const int y, const int z, const int angle)
{
    __jo_vdp1_draw_sprite3D_rotated(sprite_id, x, y, z, angle);
}

/** @brief Display a sprite in 3 dimensional space
 *  @param sprite_id Sprite Id
 *  @param x Horizontal position from the center of the screen
 *  @param y Vertical position from the center of the screen
 *  @param z Z index (depth))
 */
static  __jo_force_inline void	jo_sprite_draw3D(const int sprite_id, const int x, const int y, const int z)
{
    __jo_vdp1_draw_sprite3D(sprite_id, x, y, z);
}

/** @brief Display a sprite in 3 dimensional space
 *  @param sprite_id Sprite Id returned by jo_sprite_add(), jo_sprite_add_tga() or jo_sprite_add_image_pack()
 *  @param x Horizontal position from the top left corner
 *  @param y Vertical position from the top left corner
 *  @param z Z index (depth)
 *  @param angle Angle (Z axe)
 */
static  __jo_force_inline void	jo_sprite_draw3D_and_rotate2(const int sprite_id, const int x, const int y, const int z, const int angle)
{
    __jo_vdp1_draw_sprite3D2_rotated(sprite_id, x, y, z, angle);
}

/** @brief Display a sprite in 3 dimensional space
 *  @param sprite_id Sprite Id returned by jo_sprite_add(), jo_sprite_add_tga() or jo_sprite_add_image_pack()
 *  @param x Horizontal position from the top left corner
 *  @param y Vertical position from the top left corner
 *  @param z Z index (depth)
 */
static  __jo_force_inline void	jo_sprite_draw3D2(const int sprite_id, const int x, const int y, const int z)
{
    __jo_vdp1_draw_sprite3D2(sprite_id, x, y, z);
}

/** @brief Display a sprite on 4 points (distorted sprite)
 *  @param sprite_id Sprite Id
 *  @param four_points The corners: top left, top right, bottom right, bottom left (fixed point)
 *  @param z Z index (depth)
 *  @param centered_style_coordinates true: (0, 0) is the center of the screen, false: the top left of the screen
 */
void        jo_sprite_draw_4p_fixed(const int sprite_id, const jo_pos2D_fixed * const four_points, const jo_fixed z, const bool centered_style_coordinates);

/** @brief Display a sprite turned on the screen (any angle: the 4 corners are computed, the sprite is distorted by the VDP1)
 *  @param sprite_id Sprite Id returned by jo_sprite_add(), jo_sprite_add_tga() or jo_sprite_add_image_pack()
 *  @param x Horizontal position of the center (pixels from the center of the screen, Q16.16)
 *  @param y Vertical position of the center (pixels from the center of the screen, Q16.16)
 *  @param z Z index (depth, Q16.16)
 *  @param half_width Half of the width on the screen (pixels, Q16.16)
 *  @param half_height Half of the height on the screen (pixels, Q16.16)
 *  @param angle Angle in degree (clockwise on the screen)
 */
void        jo_sprite_draw_rotated_fixed(const int sprite_id, const jo_fixed x, const jo_fixed y, const jo_fixed z,
                                         const jo_fixed half_width, const jo_fixed half_height, const int angle);

/** @brief Display a sprite stretched along a segment on the screen (a beam, a bolt, a rope, a trail): its width across the
 *  segment, its height along it (its top at the start)
 *  @param sprite_id Sprite Id returned by jo_sprite_add(), jo_sprite_add_tga() or jo_sprite_add_image_pack()
 *  @param x0 Horizontal position of the start (pixels, Q16.16)
 *  @param y0 Vertical position of the start (pixels, Q16.16)
 *  @param x1 Horizontal position of the end (pixels, Q16.16)
 *  @param y1 Vertical position of the end (pixels, Q16.16)
 *  @param half_width Half of the width across the segment (pixels, Q16.16)
 *  @param z Z index (depth, Q16.16)
 *  @param centered_style_coordinates true: (0, 0) is the center of the screen, false: the top left of the screen
 *  @remarks The length is approximated (the longer side + half the shorter one: the width is up to 12 % off on a
 *  diagonal): one division, no square root
 */
void        jo_sprite_draw_segment_fixed(const int sprite_id, const jo_fixed x0, const jo_fixed y0, const jo_fixed x1,
                                         const jo_fixed y1, const jo_fixed half_width, const jo_fixed z,
                                         const bool centered_style_coordinates);

/*
** Anchored sprites: each sprite has an anchor, the pixel of its texture drawn at the position given to the anchored
** draws (the feet of a character, the hub of a wheel, the hand that holds a weapon, the center of an explosion). The
** frames of an animation cut to their pixels (each its own size) stay in place: each one has the anchor of the same
** point. The sprite packs give their anchors to their sprites (jo_sprite_add_pack())
*/

/** @brief Set the anchor of a sprite
 *  @param sprite_id Sprite Id
 *  @param x Horizontal position of the anchor, from the left of the texture (pixels, may be outside of it)
 *  @param y Vertical position of the anchor, from the top of the texture (pixels, may be outside of it)
 *  @remarks A new sprite has its anchor at (0, 0): its top left corner
 */
void                                    jo_sprite_set_anchor(const int sprite_id, const int x, const int y);

/** @brief Get the horizontal position of the anchor of a sprite (see jo_sprite_set_anchor())
 *  @param sprite_id Sprite Id
 *  @return Pixels from the left of the texture
 */
static  __jo_force_inline int           jo_sprite_get_anchor_x(const int sprite_id)
{
    return (__jo_sprite_anchors != (jo_sprite_anchor *)0 ? __jo_sprite_anchors[sprite_id].x : 0);
}

/** @brief Get the vertical position of the anchor of a sprite (see jo_sprite_set_anchor()): how far its top is above
 *  the anchor (the height of a character above its feet)
 *  @param sprite_id Sprite Id
 *  @return Pixels from the top of the texture
 */
static  __jo_force_inline int           jo_sprite_get_anchor_y(const int sprite_id)
{
    return (__jo_sprite_anchors != (jo_sprite_anchor *)0 ? __jo_sprite_anchors[sprite_id].y : 0);
}

/** @brief Display a sprite with its anchor at a position (see jo_sprite_set_anchor())
 *  @param sprite_id Sprite Id
 *  @param x Horizontal position of the anchor (pixels)
 *  @param y Vertical position of the anchor (pixels)
 *  @param z Z index (depth)
 *  @param flip true: flipped horizontally around the anchor (a character turned to the left: the anchor pixel stays at
 *  the position)
 *  @param centered_style_coordinates true: (0, 0) is the center of the screen, false: the top left of the screen
 *  @remarks The flip is the one given here, whatever jo_sprite_enable_horizontal_flip() (kept for the next draws). The
 *  other effects of the sprites apply (the state set before the call)
 */
void        jo_sprite_draw_anchored(const int sprite_id, const int x, const int y, const int z, const bool flip,
                                    const bool centered_style_coordinates);

/** @brief Display a sprite scaled around its anchor (see jo_sprite_set_anchor()): a shadow that shrinks, an explosion that
 *  grows, a parachute that opens, a door that turns (a horizontal scale only)
 *  @param sprite_id Sprite Id
 *  @param x Horizontal position of the anchor (pixels, Q16.16)
 *  @param y Vertical position of the anchor (pixels, Q16.16)
 *  @param z Z index (depth, Q16.16)
 *  @param scale_x Horizontal scale (JO_FIXED_1: the size of the texture)
 *  @param scale_y Vertical scale (JO_FIXED_1: the size of the texture)
 *  @param flip true: flipped horizontally around the anchor
 *  @param centered_style_coordinates true: (0, 0) is the center of the screen, false: the top left of the screen
 *  @remarks Drawn on 4 points (jo_sprite_draw_4p_fixed()): the effects of the sprites apply
 */
void        jo_sprite_draw_anchored_scaled_fixed(const int sprite_id, const jo_fixed x, const jo_fixed y, const jo_fixed z,
                                                 const jo_fixed scale_x, const jo_fixed scale_y, const bool flip,
                                                 const bool centered_style_coordinates);

/** @brief Display a sprite turned around a point of its texture (any angle: the 4 corners are computed, the sprite is
 *  distorted by the VDP1)
 *  @param sprite_id Sprite Id
 *  @param x Horizontal position of the point (pixels, Q16.16)
 *  @param y Vertical position of the point (pixels, Q16.16)
 *  @param z Z index (depth, Q16.16)
 *  @param pivot_x Horizontal position of the point in the texture, from its left (pixels, Q16.16: its center is half
 *  its width)
 *  @param pivot_y Vertical position of the point in the texture, from its top (pixels, Q16.16)
 *  @param angle Angle (jo_angle: 65536 per turn, clockwise on the screen)
 *  @param centered_style_coordinates true: (0, 0) is the center of the screen, false: the top left of the screen
 *  @remarks Turned around its center: see also jo_sprite_draw_rotated_fixed() (degrees, any size). Around its anchor:
 *  jo_sprite_draw_anchored_turned_fixed()
 */
void        jo_sprite_draw_turned_fixed(const int sprite_id, const jo_fixed x, const jo_fixed y, const jo_fixed z,
                                        const jo_fixed pivot_x, const jo_fixed pivot_y, const jo_angle angle,
                                        const bool centered_style_coordinates);

/** @brief Display a sprite turned around its anchor (see jo_sprite_set_anchor()): a blade around its hub, an arm around
 *  its shoulder, a hanging load around its hook
 *  @param sprite_id Sprite Id
 *  @param x Horizontal position of the anchor (pixels, Q16.16)
 *  @param y Vertical position of the anchor (pixels, Q16.16)
 *  @param z Z index (depth, Q16.16)
 *  @param angle Angle (jo_angle: 65536 per turn, clockwise on the screen)
 *  @param centered_style_coordinates true: (0, 0) is the center of the screen, false: the top left of the screen
 */
void        jo_sprite_draw_anchored_turned_fixed(const int sprite_id, const jo_fixed x, const jo_fixed y, const jo_fixed z,
                                                 const jo_angle angle, const bool centered_style_coordinates);

/*
** Colored shapes: VDP1 polygons of one color, drawn like the sprites (no texture, no sprite to add)
*/

/** @brief Draw a rectangle of one color (no texture): a health bar, a frame, a window of text, a fade to black
 *  @param x Horizontal position of the left edge, from the left of the screen (pixels)
 *  @param y Vertical position of the top edge, from the top of the screen (pixels)
 *  @param width Width in pixels (nothing is drawn for 0 or less)
 *  @param height Height in pixels (nothing is drawn for 0 or less)
 *  @param color RGB color (JO_COLOR_RGB(), JO_COLOR_Red...). In the 8 bits modes of the screen (640 or 704 pixels wide):
 *  a color of the palette of the screen (palette id * 256 + index, see jo_core_set_screen_palette(), JO_PALETTE_LIGHT_COLOR())
 *  @param z Depth like jo_sprite_draw3D() (bigger is farther): the rectangle is sorted with the sprites and the 3D polygons
 *  by this depth; at the same depth, in the order of the calls (the last one on top)
 *  @remarks Like a sprite: not drawn when nearer than the near clipping distance of the 3D (half the projection distance:
 *  80 in 320 x 224) or beyond the depth limit of the window (jo_3d_window()); its position is relative to the current
 *  3D window (the whole screen by default). In front of all the 3D polygons (a head-up display over a 3D game):
 *  jo_3d_set_depth_bias(-z) before the rectangles, jo_3d_set_depth_bias(0) after them (see the fighters demo)
 *  @remarks The effects of the sprites apply (the state set before the call): jo_sprite_enable_half_transparency(),
 *  jo_sprite_enable_shadow_filter(), jo_sprite_enable_dark_filter(), jo_sprite_enable_screen_doors_filter(),
 *  jo_sprite_enable_gouraud_shading() (the colors of jo_set_gouraud_shading_colors() on the corners: top left, top right,
 *  bottom right, bottom left) and jo_sprite_enable_clipping(). The color calculations (half transparency, shadow, dark,
 *  gouraud) need an RGB color: none in the 8 bits modes. The flips, the scale and the palette of the sprites are not used
 *  @remarks A health bar at the top left of the screen: a black frame and a green bar in it
 *  @code
 *  jo_sprite_draw_rectangle(8, 8, 104, 12, JO_COLOR_Black, 500);
 *  jo_sprite_draw_rectangle(10, 10, health, 8, JO_COLOR_Green, 500);
 *  @endcode
 */
void        jo_sprite_draw_rectangle(const int x, const int y, const int width, const int height, const jo_color color, const int z);

/** @brief Draw a quadrilateral of one color (no texture) on 4 points: jo_sprite_draw_4p_fixed() with a color instead of a
 *  sprite
 *  @param four_points The corners: top left, top right, bottom right, bottom left (pixels, fixed point: jo_int2fixed()).
 *  The corners are drawn (the corners 0 and 9 cover 10 pixels)
 *  @param color RGB color, or a color of the palette of the screen in the 8 bits modes (see jo_sprite_draw_rectangle())
 *  @param z Depth (fixed point, see jo_sprite_draw_rectangle())
 *  @param centered_style_coordinates true: (0, 0) is the center of the screen, false: the top left of the screen
 *  @remarks Any quadrilateral (a triangle: the last 2 corners equal). The effects of the sprites apply, its depth and its
 *  window like a sprite (see jo_sprite_draw_rectangle())
 *  @remarks A red triangle pointing up in the middle of the screen
 *  @code
 *  jo_pos2D_fixed triangle[4] = {{0, jo_int2fixed(-20)}, {jo_int2fixed(20), jo_int2fixed(20)},
 *                                {jo_int2fixed(-20), jo_int2fixed(20)}, {jo_int2fixed(-20), jo_int2fixed(20)}};
 *  jo_sprite_draw_color_4p_fixed(triangle, JO_COLOR_Red, jo_int2fixed(500), true);
 *  @endcode
 */
void        jo_sprite_draw_color_4p_fixed(const jo_pos2D_fixed * const four_points, const jo_color color, const jo_fixed z,
                                          const bool centered_style_coordinates);

/** @brief Draw a line of one color between 2 points (one command of the VDP1, 1 pixel thick)
 *  @param x0 First point, from the left of the screen (pixels)
 *  @param y0 First point, from the top of the screen (pixels)
 *  @param x1 Last point (pixels)
 *  @param y1 Last point (pixels)
 *  @param color RGB color, or a color of the palette of the screen in the 8 bits modes (see jo_sprite_draw_rectangle())
 *  @param z Depth (see jo_sprite_draw_rectangle())
 *  @remarks Both ends are drawn. The effects of the sprites apply like on jo_sprite_draw_rectangle(): with
 *  jo_sprite_enable_gouraud_shading(), the first 2 colors of jo_set_gouraud_shading_colors() at the first and the last
 *  point (a line that fades out)
 *  @remarks Cheap for the VDP1 (the pixels of the line only): a laser, a rope, a radar, a debug view of the hit boxes
 */
void        jo_sprite_draw_line(const int x0, const int y0, const int x1, const int y1, const jo_color color, const int z);

/** @brief Draw lines of one color through points (1 pixel thick)
 *  @param points The points, from the top left of the screen (pixels)
 *  @param count Count of points (2 at least)
 *  @param closed true: a line from the last point to the first one too (an outline)
 *  @param color RGB color, or a color of the palette of the screen in the 8 bits modes (see jo_sprite_draw_rectangle())
 *  @param z Depth of all the lines (see jo_sprite_draw_rectangle())
 *  @remarks One command of the VDP1 per line; 4 points closed: one command for the 4 lines (a frame, a diamond). The
 *  effects of the sprites apply (see jo_sprite_draw_line(); 4 points closed: the 4 colors of
 *  jo_set_gouraud_shading_colors() on the 4 points)
 *  @remarks The outline of a box around a sprite
 *  @code
 *  jo_pos2D box[4] = {{x, y}, {x + 31, y}, {x + 31, y + 31}, {x, y + 31}};
 *  jo_sprite_draw_polyline(box, 4, true, JO_COLOR_Yellow, 400);
 *  @endcode
 */
void        jo_sprite_draw_polyline(const jo_pos2D * const points, const int count, const bool closed,
                                    const jo_color color, const int z);

/*
 ██████╗██╗     ██╗██████╗ ██████╗ ██╗███╗   ██╗ ██████╗
██╔════╝██║     ██║██╔══██╗██╔══██╗██║████╗  ██║██╔════╝
██║     ██║     ██║██████╔╝██████╔╝██║██╔██╗ ██║██║  ███╗
██║     ██║     ██║██╔═══╝ ██╔═══╝ ██║██║╚██╗██║██║   ██║
╚██████╗███████╗██║██║     ██║     ██║██║ ╚████║╚██████╔╝
 ╚═════╝╚══════╝╚═╝╚═╝     ╚═╝     ╚═╝╚═╝  ╚═══╝ ╚═════╝
*/

/** @brief Activate sprite clipping for every sprite displayed after this call
 * @param outside Clip everything inside clipping area
 */
static  __jo_force_inline void	jo_sprite_enable_clipping(bool outside)
{
    __jo_sprite_attributes.clipping = outside ? JO_VDP1_WINDOW_OUT : JO_VDP1_WINDOW_IN;
}

/** @brief Disable sprite clipping for every sprite displayed after this call
 */
static  __jo_force_inline void	jo_sprite_disable_clipping(void)
{
    __jo_sprite_attributes.clipping = JO_VDP1_NO_WINDOW;
}


/** @brief Set user clipping area
 * @param x Horizontal coord from top left corner
 * @param y Vertical coord from top left corner
 * @param width Width of the clipping rectangle
 * @param height Height of the clipping rectangle
 * @param depth Specifies depth up to which sprites get clipped
 */
void jo_sprite_set_clipping_area(const unsigned int x, const unsigned int y, const unsigned int width, const unsigned int height, const int depth);

/** @brief Set the VDP1 drawing area (system clipping)
 *  @param width Width of the drawing area (JO_TV_WIDTH by default)
 *  @param height Height of the drawing area (JO_TV_HEIGHT by default)
 *  @remarks Useful to draw outside of the visible area of the frame buffer (512 pixels width)
 */
void jo_sprite_set_system_clipping_area(const unsigned int width, const unsigned int height);

/*
 ██████╗ ███████╗████████╗    ███████╗██████╗ ██████╗ ██╗████████╗███████╗    ██╗███╗   ██╗███████╗ ██████╗
██╔════╝ ██╔════╝╚══██╔══╝    ██╔════╝██╔══██╗██╔══██╗██║╚══██╔══╝██╔════╝    ██║████╗  ██║██╔════╝██╔═══██╗
██║  ███╗█████╗     ██║       ███████╗██████╔╝██████╔╝██║   ██║   █████╗      ██║██╔██╗ ██║█████╗  ██║   ██║
██║   ██║██╔══╝     ██║       ╚════██║██╔═══╝ ██╔══██╗██║   ██║   ██╔══╝      ██║██║╚██╗██║██╔══╝  ██║   ██║
╚██████╔╝███████╗   ██║       ███████║██║     ██║  ██║██║   ██║   ███████╗    ██║██║ ╚████║██║     ╚██████╔╝
 ╚═════╝ ╚══════╝   ╚═╝       ╚══════╝╚═╝     ╚═╝  ╚═╝╚═╝   ╚═╝   ╚══════╝    ╚═╝╚═╝  ╚═══╝╚═╝      ╚═════╝
*/

/** @brief Get a specific pixel color from image bytes
 *  @param data Bytes (raw image data)
 *  @param x Horizontal ccord in the image
 *  @param y Vertical ccord in the image
 *  @param image_width Image width (in pixels)
 *  @warning This method doesn't work for 8 bits image
 */
static  __jo_force_inline jo_color        jo_sprite_get_pixel_color(const jo_color * const data, const unsigned int x, const unsigned int y, const unsigned int image_width)
{
    return (data[x + y * image_width]);
}

/** @brief Get a specific pixel palette index from image bytes
 *  @param data Bytes (raw image data)
 *  @param x Horizontal ccord in the image
 *  @param y Vertical ccord in the image
 *  @param image_width Image width (in pixels)
 *  @warning This method only works for 8 bits image
 */
static  __jo_force_inline unsigned char     jo_sprite_get_pixel_palette_index(const unsigned char * const data, const unsigned int x, const unsigned int y, const unsigned int image_width)
{
    return (data[x + y * image_width]);
}

/** @brief Get if a specific pixel is transparent (JO_COLOR_Transparent) in image bytes
 *  @param data Bytes (raw image data)
 *  @param x Horizontal ccord in the image
 *  @param y Vertical ccord in the image
 *  @return true if the pixel is transparent otherwise false
 *  @param image_width Image width (in pixels)
 *  @warning This method doesn't work for 8 bits image
 */
static  __jo_force_inline bool        jo_sprite_is_pixel_transparent(const jo_color * const data, const unsigned int x, const unsigned int y, const unsigned int image_width)
{
    return (jo_sprite_get_pixel_color(data, x, y, image_width) == JO_COLOR_Transparent);
}

/** @brief Get sprite width
 *  @param sprite_id Sprite Id returned by jo_sprite_add(), jo_sprite_add_tga() or jo_sprite_add_image_pack()
 *  @return Sprite width
 */
static  __jo_force_inline int         jo_sprite_get_width(const int sprite_id)
{
#ifdef JO_DEBUG
    if (sprite_id < 0 || __JO_SPRITE_IS_MISSING(sprite_id))
        return (0);
#endif
    return (__jo_sprite_def[sprite_id].width);
}

/** @brief Get sprite height
 *  @param sprite_id Sprite Id returned by jo_sprite_add(), jo_sprite_add_tga() or jo_sprite_add_image_pack()
 *  @return Sprite height
 */
static  __jo_force_inline int           jo_sprite_get_height(const int sprite_id)
{
#ifdef JO_DEBUG
    if (sprite_id < 0 || __JO_SPRITE_IS_MISSING(sprite_id))
        return (0);
#endif
    return (__jo_sprite_def[sprite_id].height);
}

/** @brief Get sprite raw image contents
 *  @param sprite_id Sprite Id returned by jo_sprite_add(), jo_sprite_add_tga() or jo_sprite_add_image_pack()
 *  @return Raw image contents
 */
static  __jo_force_inline void          *jo_sprite_get_raw_data(const int sprite_id)
{
#ifdef JO_DEBUG
    if (sprite_id < 0 || __JO_SPRITE_IS_MISSING(sprite_id))
        return ((void *)0);
#endif
    return (__jo_sprite_pic[sprite_id].data);
}

/** @brief Get the color lookup table of a 16 colors texture (jo_sprite_add_4bits_lut()): its 16 entries in the VRAM. The
 *  game writes them to change the colors of the texture (an animation of its colors, all the polygons of the texture at
 *  once) or reads them to find a texture by its colors
 *  @param sprite_id Sprite Id
 *  @return The table, JO_NULL if the sprite has none (not a 16 colors texture)
 *  @remarks The smaller copies of a texture and its parts drawn near the camera (jo_3d_set_texture_mipmaps(),
 *  jo_3d_set_texture_subdivision()) share its table
 */
static  __jo_force_inline jo_color      *jo_sprite_get_lut(const int sprite_id)
{
#ifdef JO_DEBUG
    if (sprite_id < 0 || __JO_SPRITE_IS_MISSING(sprite_id))
        return ((jo_color *)0);
#endif
    // ((jo_color *)0: JO_NULL is not known by all the files that include this one)
    return (__jo_sprite_lut[sprite_id] == 0 ? (jo_color *)0 : (jo_color *)(JO_VDP1_VRAM + JO_MULT_BY_8(__jo_sprite_lut[sprite_id])));
}

/** @brief Draw a 16 colors texture with another color lookup table (until it is set back): a palette swap (the same
 *  pixels in other colors: a second player, an enemy of another rank) or the shape of a texture as a shadow (a table of
 *  the shadow color), without a copy of its pixels in the VRAM
 *  @param sprite_id Sprite Id of a 16 colors texture
 *  @param lut A table in the VRAM: the table of another 16 colors texture (jo_sprite_get_lut()), JO_NULL for none
 *  @remarks Set the table of the texture back after the draws (jo_sprite_get_lut() before the change): the draws use the
 *  table they find when they are called
 */
static  __jo_force_inline void          jo_sprite_set_lut(const int sprite_id, const jo_color * const lut)
{
#ifdef JO_DEBUG
    if (sprite_id < 0 || __JO_SPRITE_IS_MISSING(sprite_id))
        return ;
#endif
    __jo_sprite_lut[sprite_id] = (lut == (const jo_color *)0 ? 0 : (unsigned short)JO_DIV_BY_8((unsigned int)lut - JO_VDP1_VRAM));
}

/** @brief Write a color lookup table as other colors plus a light (a lamp that flickers, an alarm, a flash: all the polygons
 *  drawn with the table change at once, whatever their number)
 *  @param lut The table to write: 16 entries, in the VRAM (jo_sprite_get_lut()) or not
 *  @param colors The 16 colors without the light (a copy of the table made before the first call)
 *  @param r Red added to each color (color levels, 0 to 31; negative: darker)
 *  @param g Green added
 *  @param b Blue added
 *  @remarks Its first entry (the see-through pixels) and its last one are not written; a channel stays between 0 and 31
 */
void                                    jo_lut_add_light(jo_color * const lut, const jo_color * const colors, const int r, const int g, const int b);

/*
███████╗████████╗ █████╗ ████████╗██╗███████╗████████╗██╗ ██████╗███████╗
██╔════╝╚══██╔══╝██╔══██╗╚══██╔══╝██║██╔════╝╚══██╔══╝██║██╔════╝██╔════╝
███████╗   ██║   ███████║   ██║   ██║███████╗   ██║   ██║██║     ███████╗
╚════██║   ██║   ██╔══██║   ██║   ██║╚════██║   ██║   ██║██║     ╚════██║
███████║   ██║   ██║  ██║   ██║   ██║███████║   ██║   ██║╚██████╗███████║
╚══════╝   ╚═╝   ╚═╝  ╚═╝   ╚═╝   ╚═╝╚══════╝   ╚═╝   ╚═╝ ╚═════╝╚══════╝
*/

/** @brief Get sprite count
 *  @return Count
 */
static  __jo_force_inline int         jo_sprite_count(void)
{
    return (jo_get_last_sprite_id() + 1);
}

/** @brief Get sprite memory usage
 *  @return Sprite memory usage percent
 *  @remarks jo_printf(0, 0, "Sprite memory usage: %d%%  ", jo_sprite_usage_percent());
 */
int                                   jo_sprite_usage_percent(void);

/** @brief Get the free sprite memory (VDP1 VRAM)
 *  @return Free bytes for the next sprites
 */
unsigned int                          jo_sprite_free_memory(void);

#ifdef __cplusplus
}
#endif

#endif /* !__JO_SPRITES_H__ */

/*
** END OF FILE
*/
