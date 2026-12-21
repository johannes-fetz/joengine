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
/** @file lamp.h
 *  @author Johannes Fetz
 *
 *  @brief Jo Engine lamps: the lights of a level (section LGHT of a JOL file, see Documentation/level_format.md), each one
 *  with its halo (jo/glow.h), the lamp itself (a small sphere of its color) and what it does (it flickers, it pulses, its
 *  color changes)
 *
 *  - A lamp that is not baked is a point light (jo/light.h)
 *  - A baked lamp costs nothing: its light is in the colors of the corners of the polygons of the models, made with the
 *    level; the part of it that changes is in color lookup tables of 16 colors textures (the materials of the models that
 *    give their table to a lamp have the lamp + 1 in the high byte of their value and the level of the table in its low
 *    byte), that jo_3d_lamps_update() writes
 *
 *  Usage:
 *      level = jo_level_load("LEVEL.JOL");
 *      jo_3d_lamps_add_level(level);
 *      model = jo_3d_load_model(...);                   (each model of the level)
 *      jo_3d_lamps_add_model_tables(model);
 *      ...
 *      jo_3d_lamps_update(time);                        (each frame, before the scene is drawn)
 *      jo_3d_lamps_draw(time);                          (with the scene)
 *      jo_3d_glows_draw(...);                           (their halos: see jo/glow.h)
 *
 *  The scene of a level (jo/scene.h) does all of it. Which kind of lamp to choose and what each one costs:
 *  Documentation/lighting.md
 *
 *  In the makefile of the game: JO_COMPILE_WITH_3D_MODULE = 1 and JO_COMPILE_WITH_FS_MODULE = 1.
 */

#ifndef __JO_LAMP_H__
# define __JO_LAMP_H__

#ifdef __cplusplus
extern "C" {
#endif

#if defined(JO_COMPILE_WITH_3D_SUPPORT) && defined(JO_COMPILE_WITH_FS_SUPPORT)

/** @brief Most lamps */
# define JO_3D_LAMP_MAX                     (32)
/** @brief Most color lookup tables of all the lamps */
# define JO_3D_LAMP_TABLE_MAX               (96)
/** @brief The full intensity of a lamp */
# define JO_3D_LAMP_FULL                    (256)

/** @brief Add a lamp
 *  @param record The lamp (a record of the section LGHT, or made by the game: JO_LEVEL_LGHT_RECORD_DEFAULTS)
 *  @return Id of the lamp, -1 if there are too many lamps
 *  @remarks Its halo is added to the glows, its light to the point lights when it is not baked
 */
int                                 jo_3d_lamp_add(const jo_level_lght_record * const record);

/** @brief Add the lamps of a level (its section LGHT)
 *  @param level Level
 *  @return Number of lamps added (their Ids: from the number of lamps before the call, in the order of the section)
 */
int                                 jo_3d_lamps_add_level(jo_level * const level);

/** @brief Give to the baked lamps the color lookup tables of a model: the tables of its materials lit by a lamp (see above)
 *  @param model Model (loaded with jo_3d_set_uniform_gouraud_skipped(false): a polygon drawn without gouraud would use a
 *  copy of its table that the lamps don't write)
 *  @remarks Call it after the lamps are added. A table shared by several models is kept once
 */
void                                jo_3d_lamps_add_model_tables(const jo_3d_model * const model);

/** @brief The halos of the lamps of a level are also seen in a floor (the lamps with LGHT.reflected, see
 *  jo_3d_glow_add_reflection())
 *  @param floor_y Height of the floor (world, Q16.16)
 *  @param intensity Intensity of a reflection for a halo at its full intensity (0 to 256)
 */
void                                jo_3d_lamps_reflect_in_floor(const jo_fixed floor_y, const int intensity);

/** @brief The lamps at a time: the ones that flicker, pulse or change color; their halos, their lights and their color
 *  lookup tables follow (a few hundred words written for the tables of a level, whatever the number of polygons)
 *  @param time Time (frames or ticks)
 *  @remarks Call it once per frame before the scene is drawn. A table is only written when its lamp changed
 */
void                                jo_3d_lamps_update(const int time);

/** @brief Draw the lamps themselves (their small spheres, with the current matrix: in a reflected view too)
 *  @param time Time (they turn slowly)
 */
void                                jo_3d_lamps_draw(const int time);

/** @brief Move a lamp (its halo and its light follow; a baked light stays where it was made)
 *  @param id Id of the lamp
 *  @param position Position (world, Q16.16)
 */
void                                jo_3d_lamp_set_position(const int id, const jo_pos3D_fixed * const position);

/** @brief Position of a lamp
 *  @param id Id of the lamp
 *  @return Position (world, Q16.16), JO_NULL: no such lamp
 */
const jo_pos3D_fixed                *jo_3d_lamp_get_position(const int id);

/** @brief Change the color of a lamp (its halo, its sphere, its light and its tables follow)
 *  @param id Id of the lamp
 *  @param r Red (0 to 255)
 *  @param g Green
 *  @param b Blue
 */
void                                jo_3d_lamp_set_color(const int id, const unsigned char r, const unsigned char g, const unsigned char b);

/** @brief Change the intensity of a lamp (a lamp with an effect that changes it gets it back at the next update)
 *  @param id Id of the lamp
 *  @param intensity Intensity (0: off, JO_3D_LAMP_FULL: its strength)
 */
void                                jo_3d_lamp_set_intensity(const int id, const int intensity);

/** @brief The point light of a lamp (to change how it is computed: jo_3d_point_light_set_dynamic()...)
 *  @param id Id of the lamp
 *  @return Id of the light, -1: none (a baked lamp)
 */
int                                 jo_3d_lamp_get_light(const int id);

/** @brief The glow of a lamp (jo/glow.h)
 *  @param id Id of the lamp
 *  @return Id of the glow, -1: none
 */
int                                 jo_3d_lamp_get_glow(const int id);

/** @brief Number of lamps
 *  @return Count
 */
int                                 jo_3d_lamps_count(void);

/** @brief Remove all the lamps (their spheres are freed; their glows and their lights stay: jo_3d_glows_clear(),
 *  jo_3d_point_lights_clear()) */
void                                jo_3d_lamps_clear(void);

#endif /* !JO_COMPILE_WITH_3D_SUPPORT || !JO_COMPILE_WITH_FS_SUPPORT */

#ifdef __cplusplus
}
#endif

#endif /* !__JO_LAMP_H__ */

/*
** END OF FILE
*/
