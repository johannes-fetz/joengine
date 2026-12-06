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
/** @file decal.h
 *  @author Johannes Fetz
 *
 *  @brief Marks flat on the walls of the cells: the impacts of the bullets, scorch marks, splashes. They stay (the oldest one
 *  is replaced by a new one) and are drawn cell by cell, one draw per cell seen (a draw of a 3D sprite costs about 85
 *  microseconds: 2 ms per frame for 24 marks)
 *
 *  - jo_decals_create(): the sprite of the marks, their size, how many of them
 *  - jo_decal_add(): a mark where a ray hit a wall (jo_cells_ray_hit() gives the normal), flat on it
 *  - jo_decals_draw(): after the cells (the camera matrix is the current matrix), sorted before the walls
 *  @remarks Marks on something that moves (a door) are drawn by the game: jo_3d_draw_sprite() at its position
 */

#ifndef __JO_DECAL_H__
# define __JO_DECAL_H__

#ifdef __cplusplus
extern "C" {
#endif

#if defined(JO_COMPILE_WITH_FS_SUPPORT) && defined(JO_COMPILE_WITH_3D_SUPPORT)

/** @brief Create the marks (the previous ones are freed)
 *  @param sprite_id Sprite of a mark (its texture)
 *  @param size Size of a mark in the world (Q16.16)
 *  @param count Marks at most (the oldest one replaced by a new one)
 *  @param gouraud_table Gouraud table of the marks (jo_3d_add_gouraud_tables(): a neutral one, the light of the lamps tints
 *  them, see jo_3d_point_lights_sample()), 0: none
 *  @return false if there is no memory
 */
bool                                jo_decals_create(const int sprite_id, const jo_fixed size, const int count,
                                                     const unsigned short gouraud_table);

/** @brief Free the marks */
void                                jo_decals_free(void);

/** @brief Remove all the marks (a new level) */
void                                jo_decals_clear(void);

/** @brief Add a mark flat on a wall, a floor or a ceiling
 *  @param position Point (world): a little in front of the surface (the point hit + its normal: no fight with the wall)
 *  @param normal Normal of the surface (length 1, see jo_cells_ray_hit())
 */
void                                jo_decal_add(const jo_pos3D_fixed * const position, const jo_pos3D_fixed * const normal);

/** @brief Draw the marks in the cells seen (jo_cells_draw() before), each cell with its depth bias, its window (a room seen
 *  through a door) and the light of its lamps
 *  @param sort_bias Sorted this much nearer than the walls (world units: the sort uses the nearest corner of a polygon, the
 *  nearest corner of a wall is up to a few dozen units nearer than the mark)
 */
void                                jo_decals_draw(const int sort_bias);

#endif /* !JO_COMPILE_WITH_FS_SUPPORT && JO_COMPILE_WITH_3D_SUPPORT */

#ifdef __cplusplus
}
#endif

#endif /* !__JO_DECAL_H__ */

/*
** END OF FILE
*/
