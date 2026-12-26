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
/** @file particle.c
 *  @author Johannes Fetz
 *
 *  @brief Debris and particles that fly and fall (see jo/particle.h)
 */

#include <stdbool.h>
#include "jo/conf.h"
#include "jo/types.h"
#include "jo/sega_saturn.h"
#include "jo/smpc.h"
#include "jo/core.h"
#include "jo/tools.h"
#include "jo/math.h"
#include "jo/particle.h"

/** @brief A turn (degrees) */
#define JO_PARTICLE_TURN                    (360)
/** @brief Milliseconds per second */
#define JO_PARTICLE_MS_PER_SECOND           (1000)

void                                        jo_particles_clear(jo_particles * const particles)
{
    int                                     k;

    for (k = 0; k < particles->count; ++k)
        particles->particles[k].life = 0;
    particles->next = 0;
}

void                                        jo_particles_init(jo_particles * const particles, jo_particle * const array, const int count,
                                                              const int gravity, const int landed_life, const int landed_pitch)
{
    particles->particles = array;
    particles->count = count;
    particles->gravity = gravity;
    particles->landed_life = landed_life;
    particles->landed_pitch = landed_pitch;
    jo_particles_clear(particles);
}

jo_particle                                 *jo_particle_add(jo_particles * const particles)
{
    jo_particle                             *p;

    p = &particles->particles[particles->next];
    particles->next = particles->next + 1 == particles->count ? 0 : particles->next + 1;
    jo_memset(p, 0, sizeof(*p));
    p->floor = JO_PARTICLE_NO_FLOOR;
    return (p);
}

static  __jo_force_inline short             jo_particle_turn(const short angle, const int spin, const int elapsed)
{
    int                                     a;

    a = (angle + spin * elapsed / JO_PARTICLE_MS_PER_SECOND) % JO_PARTICLE_TURN;
    return ((short)(a < 0 ? a + JO_PARTICLE_TURN : a));
}

void                                        jo_particles_update(jo_particles * const particles, const int elapsed)
{
    const jo_fixed                          gravity = jo_int2fixed(particles->gravity) * elapsed / JO_PARTICLE_MS_PER_SECOND;
    jo_particle                             *p;
    int                                     k;

    for (k = 0, p = particles->particles; k < particles->count; ++k, ++p)
    {
        if (p->life <= 0)
            continue;
        p->life -= elapsed;
        if (p->life <= 0 || p->landed)
        {
            if (p->life < 0)
                p->life = 0;
            continue;
        }
        p->speed.y += gravity;
        p->position.x += p->speed.x / JO_PARTICLE_MS_PER_SECOND * elapsed;
        p->position.y += p->speed.y / JO_PARTICLE_MS_PER_SECOND * elapsed;
        p->position.z += p->speed.z / JO_PARTICLE_MS_PER_SECOND * elapsed;
        // (a drop does not turn)
        if ((p->yaw | p->pitch | p->spin_yaw | p->spin_pitch) != 0)
        {
            p->yaw = jo_particle_turn(p->yaw, p->spin_yaw, elapsed);
            p->pitch = jo_particle_turn(p->pitch, p->spin_pitch, elapsed);
        }
        if (p->position.y >= p->floor)
        {
            p->position.y = p->floor;
            p->landed = true;
            if (particles->landed_pitch != JO_PARTICLE_KEEP_PITCH)
                p->pitch = (short)particles->landed_pitch;
            if (particles->landed_life > 0)
                p->life = particles->landed_life;
        }
    }
}

/*
** END OF FILE
*/
