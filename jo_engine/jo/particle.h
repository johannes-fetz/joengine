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
/** @file particle.h
 *  @author Johannes Fetz
 *
 *  @brief Debris and particles that fly and fall: drops of blood, shards of glass, a cap knocked off a head, sparks, empty
 *  cases. The engine moves them (speed, gravity, spin, landing on a floor, life), the game draws them as it wants (sprites,
 *  models, a mark on the floor with jo_decal_add())
 *
 *  - jo_particles_init(): an array of particles of the game, the gravity, what they do once landed
 *  - jo_particle_add(): the next particle (the oldest one is replaced): the game sets its position, speed, floor, life
 *  - jo_particles_update(): once per frame
 *  - jo_particle_is_alive(): the ones to draw
 */

#ifndef __JO_PARTICLE_H__
# define __JO_PARTICLE_H__

#ifdef __cplusplus
extern "C" {
#endif

/** @brief No floor: the particle falls until its life ends (drops of blood in the air) */
# define JO_PARTICLE_NO_FLOOR               (0x7FFFFFFF)
/** @brief The pitch of a particle doesn't change when it lands (see jo_particles_init()) */
# define JO_PARTICLE_KEEP_PITCH             (-1)

/** @brief A particle */
typedef struct
{
    jo_pos3D_fixed                  position;       // World (Q16.16)
    jo_pos3D_fixed                  speed;          // World units per second (Q16.16, Saturn Y: down positive)
    jo_fixed                        floor;          // The Y it lands at (jo_cells_floor()), JO_PARTICLE_NO_FLOOR: none
    short                           yaw;            // Degrees (jo_3d_rotate_matrix_y() to draw it)
    short                           pitch;          // Degrees (jo_3d_rotate_matrix_x())
    short                           spin_yaw;       // Degrees per second, in the air
    short                           spin_pitch;     // Degrees per second, in the air
    int                             life;           // Milliseconds left, 0: free
    bool                            landed;         // On its floor: it stays (no move, no spin)
    const void                      *data;          // Free for the game (the entity it came from...)
}                                   jo_particle;

/** @brief Particles of the same kind */
typedef struct
{
    jo_particle                     *particles;     // The array of the game
    int                             count;
    int                             next;           // The next one given by jo_particle_add()
    int                             gravity;        // World units per second per second
    int                             landed_life;    // Milliseconds it stays once landed, 0: its life goes on
    int                             landed_pitch;   // Its pitch once landed (90: flat on the floor), JO_PARTICLE_KEEP_PITCH
}                                   jo_particles;

/** @brief Create particles of a kind (all free)
 *  @param particles Particles
 *  @param array Array of the game (count particles)
 *  @param count Number of particles: the oldest one is replaced by a new one
 *  @param gravity World units per second per second (400 for a drop, 900 for a shard of glass)
 *  @param landed_life Milliseconds a particle stays once landed (a cap: 6000), 0: its life goes on
 *  @param landed_pitch The pitch of a particle once landed (90: flat), JO_PARTICLE_KEEP_PITCH
 */
void                                jo_particles_init(jo_particles * const particles, jo_particle * const array, const int count,
                                                      const int gravity, const int landed_life, const int landed_pitch);

/** @brief Remove all the particles (a new level) */
void                                jo_particles_clear(jo_particles * const particles);

/** @brief The next particle (the oldest one is replaced), set to zero without a floor: the game sets its position, speed,
 *  floor, angles, spins, life (> 0) and data
 *  @param particles Particles
 *  @return The particle
 */
jo_particle                         *jo_particle_add(jo_particles * const particles);

/** @brief Move the particles: gravity, then the speed, the spins; on its floor a particle lands
 *  @param particles Particles
 *  @param elapsed Milliseconds since the last update
 */
void                                jo_particles_update(jo_particles * const particles, const int elapsed);

/** @brief Check if a particle is alive (to draw it)
 *  @param particle Particle
 *  @return true if alive
 */
static  __jo_force_inline bool      jo_particle_is_alive(const jo_particle * const particle)
{
    return (particle->life > 0);
}

#ifdef __cplusplus
}
#endif

#endif /* !__JO_PARTICLE_H__ */

/*
** END OF FILE
*/
