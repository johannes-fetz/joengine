/** @file pc_slave.c
 *  @brief The slave CPU: its jobs on a stack of their own, in turn with the master CPU
 *
 *  A job starts as soon as it is given, and goes on until its end or until it waits for something: the master CPU then goes on, and
 *  comes back to it each time it waits itself. Only one of them runs at a time, so nothing has to be protected. A VBLANK is always made
 *  by the master CPU, on the stack of the program (the window and the graphics card are used from there).
 */
#include <stdbool.h>
#include "../jo/pc.h"
#include "pc_internal.h"

#define MANY_PAUSES     1024    // of a CPU in the same VBLANK, both of them waiting: only the next one can end that
#define MANY_TURNS      64

static struct { void (*function)(void *argument); void *argument; } job;    // (no function: none)
static bool             in_job;
static bool             master_blocked;     // it waits for the end of the job, and for nothing else

static void             slave_cpu(void)
{
    while (true)
    {
        job.function(job.argument);
        job.function = NULL;
        in_job = false;
        pc_system_change(slave_cpu);
    }
}

static void             job_goes_on(void)
{
    in_job = true;
    pc_system_change(slave_cpu);
}

static void             master_goes_on(void)
{
    in_job = false;
    pc_system_change(slave_cpu);
}

_Bool                   pc_slave_busy(void) { return job.function != NULL; }

_Bool                   pc_slave_turn(void)
{
    const unsigned int  now = pc_vblanks;

    if (in_job)
        while (pc_vblanks == now)
            master_goes_on();
    else if (job.function != NULL && !master_blocked)
        job_goes_on();
    return in_job;
}

void                    __jo_pc_slave_finish(void)
{
    if (in_job)
        return;
    master_blocked = true;
    while (job.function != NULL)
    {
        job_goes_on();
        if (job.function != NULL)
            __jo_pc_wait_vblank();
    }
    master_blocked = false;
}

void                    __jo_pc_slave_job(void (*function)(void *argument), void *argument)
{
    if (in_job)
    {
        function(argument);
        return;
    }
    __jo_pc_slave_finish();
    job.function = function;
    job.argument = argument;
    job_goes_on();
}

void                    __jo_pc_turn(void)
{
    if (in_job && !master_blocked)
        master_goes_on();
    else if (!in_job && !master_blocked && job.function != NULL)
        job_goes_on();
}

void                    __jo_pc_pause(void)
{
    static unsigned int since[2], pauses[2];

    if (since[in_job] != pc_vblanks)
        pauses[in_job] = 0;
    since[in_job] = pc_vblanks;
    if (++pauses[in_job] > MANY_PAUSES)
        __jo_pc_wait_vblank();
    else
        __jo_pc_turn();
}

void                    __jo_pc_loop(void)
{
    static unsigned int since, turns;

    if (in_job || job.function == NULL)
    {
        __jo_pc_wait_vblank();
        return;
    }
    if (since != pc_vblanks)
        turns = 0;
    since = pc_vblanks;
    if (++turns > MANY_TURNS)
        __jo_pc_wait_vblank();
    else
        __jo_pc_turn();
}
