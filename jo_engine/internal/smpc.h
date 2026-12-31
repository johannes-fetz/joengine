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
/** @file internal/smpc.h
 *  @author Johannes Fetz
 *
 *  @brief SMPC: internal functions of the engine (see jo/smpc.h)
 *  @warning Not part of the API: only for the source files of the engine (included after jo/smpc.h). The games
 *  include jo/jo.h, which doesn't include this file
 *  @bug No known bugs.
 */

#ifndef __JO_INTERNAL_SMPC_H__
# define __JO_INTERNAL_SMPC_H__

/** @brief SMPC status, refreshed every frame (Internal usage) */
extern jo_smpc_status   __jo_smpc_status;

/** @brief Bytes of a date and time for the SMPC */
# define JO_SMPC_CLOCK_SIZE                             (7)
/** @brief The language of the console in the battery-backed memory of the SMPC */
# define JO_SMPC_LANGUAGE_SHIFT                         (24)
# define JO_SMPC_LANGUAGE_MASK                          (0x0fu)
# define JO_SMPC_MEMORY_LANGUAGE(MEMORY)                (((MEMORY) >> JO_SMPC_LANGUAGE_SHIFT) & JO_SMPC_LANGUAGE_MASK)
# define JO_SMPC_MEMORY_WITH_LANGUAGE(MEMORY, LANGUAGE) (((MEMORY) & ~(JO_SMPC_LANGUAGE_MASK << JO_SMPC_LANGUAGE_SHIFT)) | \
                                                         ((unsigned int)(LANGUAGE) & JO_SMPC_LANGUAGE_MASK) << JO_SMPC_LANGUAGE_SHIFT)

/** @brief Set the clock of the console (Internal usage, see jo_setdate())
 *  @param clock Year (2 bytes), day of the week << 4 | month, day, hour, minute, second: BCD, but the month
 */
void                    __jo_smpc_set_clock(const unsigned char clock[JO_SMPC_CLOCK_SIZE]);

/** @brief Write the battery-backed memory of the SMPC (Internal usage, see jo_set_current_language())
 *  @param memory The 4 bytes, as in jo_smpc_status
 */
void                    __jo_smpc_set_memory(const unsigned int memory);

/** @brief Read the light guns (Internal usage): called first in the VBLANK-IN interrupt (before any other read of TVSTAT,
 *  which clears the flag of the latch)
 */
void                    __jo_smpc_gun_vblank(void);

#endif /* !__JO_INTERNAL_SMPC_H__ */

/*
** END OF FILE
*/
