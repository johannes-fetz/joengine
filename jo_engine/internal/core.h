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
/** @file internal/core.h
 *  @author Johannes Fetz
 *
 *  @brief Core: internal functions of the engine (see jo/core.h)
 *  @warning Not part of the API: only for the source files of the engine (included after jo/core.h). The games
 *  include jo/jo.h, which doesn't include this file
 *  @bug No known bugs.
 */

#ifndef __JO_INTERNAL_CORE_H__
# define __JO_INTERNAL_CORE_H__
/** @brief The memory zones of jo_malloc() (Internal usage): added by the first call only (jo_core_init(), or a new of a
 *  global object of C++ before it)
 *  @return false if the memory is outside of the user RAM area (JO_DEBUG)
 */
bool    __jo_init_memory(void);
/** @brief The interrupts of the engine are set (Internal usage): the code before (the constructors of C++) runs with the
 *  interrupts masked
 */
extern bool    __jo_core_started;

#ifdef JO_DEBUG

/** @brief The error screen (or the handler of jo_core_set_error_handler()) (Internal usage): out of the hot code, one copy */
void    __jo_core_error(char *message, const char *function) __attribute__((cold, noinline));

#if defined(JO_COMPILE_WITH_PRINTF_SUPPORT) && !defined(JO_PC)
/** @brief The error screen of the CPU exceptions (Internal usage): JO_DEBUG and the printf module (it shows the registers) */
# define JO_CORE_EXCEPTION_SCREEN
#endif

#ifdef JO_CORE_EXCEPTION_SCREEN

/** @brief The registers of a CPU at a CPU exception (Internal usage), written by its handler (see core.c) through the
 *  cache-through address: read the same way (the slave CPU writes them, the master CPU shows them)
 *  @remarks Its size and the order of its fields are used by the handlers (assembly)
 */
typedef struct
{
    /** @brief Vector of the exception (4, 6, 9 or 10), 0: none. Written last */
    unsigned int    vector;
    /** @brief R0 to R15 (R15: the stack pointer before the exception) */
    unsigned int    r[16];
    /** @brief PC and SR saved by the exception */
    unsigned int    pc;
    unsigned int    sr;
    unsigned int    pr;
    unsigned int    gbr;
    unsigned int    vbr;
    unsigned int    mach;
    unsigned int    macl;
}                   __jo_core_exception_registers;

/** @brief The registers of the slave CPU at its CPU exception (Internal usage, see __jo_core_exception_registers) */
extern __jo_core_exception_registers    __jo_core_slave_exception;

/** @brief Show the error screen of a CPU exception (Internal usage): the interrupts masked, on the top of the stack of
 *  the master CPU, the program stops there
 *  @param registers The registers (cache-through address)
 *  @warning Master CPU only
 */
void    __jo_core_show_exception(const volatile __jo_core_exception_registers *registers) __attribute__((noreturn));

#ifdef JO_COMPILE_WITH_DUAL_CPU_SUPPORT
/** @brief The handlers of the CPU exceptions of the slave CPU, in its vector table (Internal usage)
 *  @warning Slave CPU only, after its vector base register is set
 */
void    __jo_core_init_slave_exceptions(void);
#endif

#ifdef JO_CORE_WATCHDOG
/** @brief Start the watchdog of a CPU (Internal usage, -DJO_CORE_WATCHDOG with JO_DEBUG, a diagnostic): the PC of the CPU
 *  sampled about 50 times per second, the error screen shows them when no frame ended for JO_CORE_WATCHDOG_SECONDS
 *  @param slave The CPU (true: the slave CPU, its interrupts at level 14 at most)
 *  @warning On the CPU itself
 */
void    __jo_core_watchdog_install(const bool slave);

/** @brief Check the headers of the blocks of the memory zones (Internal usage, JO_CORE_WATCHDOG: at each frame)
 *  @param previous The block before the broken one: address, size, the code that asked for it, zone (-1: free)
 *  @return The first broken header, JO_NULL if none
 */
const void  *__jo_memory_check(unsigned int * const previous);
#endif

#endif /* !JO_CORE_EXCEPTION_SCREEN */

#endif /* !JO_DEBUG */

/** @brief A pause in a busy wait loop (Internal usage): a division of the CPU (39 cycles), waited for
 *  @remarks Used where a CPU has nothing to do (the slave CPU waiting for a job, the master CPU for the VBLANK): an
 *           emulator runs 3 instructions for the 39 cycles instead of about 15 of a loop on the flag (Mednafen emulates
 *           the wait of the division unit: a game emulated 186 -> 193 % of the real time), and no bus access.
 *           Not in the waits of the master CPU for the VDP1 (__jo_vdp1_end_frame()): a view of a level went from 30 to
 *           25 frames per second (measured, not explained)
 *  @warning The division unit is changed: never between the start of a division and the read of its quotient (the
 *           interrupts save and restore it)
 */
static  __jo_force_inline void      __jo_core_pause(void)
{
#ifdef JO_PC
    __jo_pc_wait_vblank();
#else
    jo_cpu_pause();
#endif
}

#ifdef JO_COMPILE_WITH_DUAL_CPU_SUPPORT

/** @brief Check if the slave CPU started (Internal usage)
 *  @return false if the slave CPU didn't start (the jobs are executed by the master CPU)
 */
bool    __jo_core_is_slave_running(void);

/** @brief Add a job to the queue of the slave CPU (Internal usage)
 *  @param function Function executed by the slave CPU
 *  @param argument Argument of the function
 *  @remarks The jobs are executed in order. The master CPU waits only if the queue is full.
 *           If the slave CPU didn't start, the function is executed now by the master CPU
 *  @remarks The slave CPU purges its cache before each job: the job reads the data written by the master CPU before this call
 */
void    __jo_core_add_slave_job(const jo_slave_job_function function, void *argument);
/** @brief A pause in a job of the slave CPU that waits for something (in a loop): the next job of the queue is done meanwhile, if there is one
 *  @remarks The VDP1 commands of the frame are sent in time when the job waits for an image to be displayed
 */
void    __jo_core_slave_job_wait(void);

#endif /* !JO_COMPILE_WITH_DUAL_CPU_SUPPORT */

/** @brief VBLANKs per frame (Internal usage, see jo_core_set_framerate()); read by the slave CPU with JO_SHARED() */
extern unsigned int                 __jo_core_framerate;

/** @brief Wait for the next VBLANK: the frame begins there (Internal usage)
 *  @remarks After a late frame, the next ones begin as soon as they can: their images can stay a VBLANK behind the CPUs, that wait for them. A frame
 *  dropped puts them in time again
 */
void    __jo_core_drop_frame(void);

/** @brief Wait for the end of the current frame (Internal usage)
 *  @remarks Send the VDP1 commands and wait for jo_core_get_framerate() VBLANK
 */
void                                __jo_core_synch(void);

/** @brief Set an interrupt handler in the vector table (Internal usage)
 *  @param vector Interrupt vector number (JO_VECTOR_VBLANK_IN, etc)
 *  @param handler Function declared with __attribute__((interrupt_handler))
 */
void                                __jo_core_set_interrupt_handler(const unsigned int vector, jo_interrupt_handler handler);

/** @brief Unmask SCU interrupts (Internal usage)
 *  @param mask Interrupts (JO_SCU_INT_VBLANK_IN, etc)
 */
void                                __jo_core_enable_scu_interrupts(const unsigned int mask);

/** @brief Mask SCU interrupts (Internal usage)
 *  @param mask Interrupts (JO_SCU_INT_VBLANK_IN, etc)
 */
void                                __jo_core_disable_scu_interrupts(const unsigned int mask);

/** @brief Write the SCU interrupt mask again at the end of a SCU interrupt handler (Internal usage)
 *  @remarks When the CPU takes a SCU interrupt, the SCU masks all its interrupts (JO_SCU_IMS = JO_SCU_INT_ALL):
 *           without this call, no other SCU interrupt happens (the BIOS handlers do the same)
 */
void                                __jo_core_restore_scu_mask(void);

/** @brief Get CPU status register (Internal usage)
 *  @return Status register value
 */
static  __jo_force_inline unsigned int  __jo_core_get_sr(void)
{
    unsigned int                    sr;

#ifdef JO_PC
    // (the interrupts only happen in the waits: nothing to mask)
    sr = 0;
#else
    __asm__ volatile ("stc sr, %0" : "=r" (sr));
#endif
    return (sr);
}

/** @brief Check if the code runs on the slave CPU (Internal usage)
 *  @remarks The stack of the slave CPU is at the start of the high work RAM, below JO_WORK_RAM_SLAVE_STACK_TOP
 */
static  __jo_force_inline bool      __jo_core_on_slave_cpu(void)
{
    unsigned int                    sp;

#ifdef JO_PC
    (void)sp;
    return (false);
#else
    __asm__ volatile ("mov r15, %0" : "=r" (sp));
    sp &= ~JO_CACHE_THROUGH(0);
    return (sp >= JO_WORK_RAM_HIGH && sp <= JO_WORK_RAM_SLAVE_STACK_TOP);
#endif
}

/** @brief Set CPU status register (Internal usage)
 *  @param sr Status register value (JO_SH2_SR_INTERRUPT_MASK bits: interrupt mask level)
 */
static  __jo_force_inline void      __jo_core_set_sr(const unsigned int sr)
{
#ifdef JO_PC
    (void)sr;
#else
    __asm__ volatile ("ldc %0, sr" : : "r" (sr) : "memory");
#endif
}

/** @brief true while jo_core_run() runs the callbacks of a frame (Internal usage, see __jo_vdp2_end_frame()) */
extern volatile bool                __jo_core_frame_open;

/** @brief Mask all interrupts (Internal usage)
 *  @return Previous status register for __jo_core_restore_interrupts()
 */
static  __jo_force_inline unsigned int  __jo_core_disable_interrupts(void)
{
    unsigned int                    sr;

    sr = __jo_core_get_sr();
    __jo_core_set_sr(sr | JO_SH2_SR_INTERRUPT_MASK);
    return (sr);
}

/** @brief Called at the end of the VBLANK-IN interrupt, out of the use of the B-bus: a big copy to the VRAM of the VDP2 has all the VBLANK. JO_NULL: none
 *  (Internal usage)
 */
extern void                 (*__jo_core_copy_vblank)(void);

/** @brief Called first in the VBLANK-IN interrupt (true), then in the VBLANK-OUT interrupt (false): what works line by line. JO_NULL: none (Internal usage) */
extern void                 (*__jo_core_lines_vblank)(const bool in);

/** @brief Around the accesses of a CPU to the VDP1 or the VDP2 (memory, registers) while the other CPU can use the SCU DMA: words are lost on a console
 *  when both use the bus (Internal usage: a game has jo_vdp2_begin_access()). Can be nested. The VBLANK interrupt does it for its callbacks
 */
void                        __jo_bus_begin(void);
void                        __jo_bus_end(void);

#ifdef JO_DEBUG
/** @brief Compare a part of the words of a copy with their source: jo_core_get_vram_copy_errors() counts the wrong ones (Internal usage) */
void                        __jo_check_vram_copy(const void * const src, const void * const dest, const unsigned int size);
#endif

/** @brief Restore interrupts masked by __jo_core_disable_interrupts() (Internal usage)
 *  @param sr Value returned by __jo_core_disable_interrupts()
 */
static  __jo_force_inline void      __jo_core_restore_interrupts(const unsigned int sr)
{
    __jo_core_set_sr(sr);
}

#endif /* !__JO_INTERNAL_CORE_H__ */

/*
** END OF FILE
*/
