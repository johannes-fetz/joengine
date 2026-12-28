/** @file pc_sdl_threads.c
 *  @brief The cores of the computer, for the drawing: a work cut in parts, each core takes the next one as soon as it is ready
 *
 *  A core can be late: asleep to save power, or busy with another program. The others do its share then, and nobody waits for it.
 */
#include <stdbool.h>
#include "pc_sdl.h"

#define MOST_CORES      PC_MOST_PARTS
#define NEXT_BITS       8               // of the ticket: the next part to take. The others: which work it is
#define NEXT_MASK       ((1 << NEXT_BITS) - 1)
#define AWAKE           4000            // looks for some work before a core sleeps: to wake up takes longer than most of the works

static int              count = 0;              // with the main one
static int              parts = 1;
static SDL_atomic_t     ticket, left, asleep, helped;
static int              works = 0;
static SDL_sem          *start;
static pc_job           job;
static const void       *what;

/* (the ticket is still the same once the job is read: it was the right one) */
static void             take_parts(bool helps)
{
    for (;;)
    {
        const int       now = SDL_AtomicGet(&ticket), part = now & NEXT_MASK;
        const pc_job    to_do = job;
        const void * const data = what;

        if (part >= parts)
            return;
        if (!SDL_AtomicCAS(&ticket, now, now + 1))
            continue;
        if (helps)
            SDL_AtomicAdd(&helped, 1);
        to_do(part, parts, data);
        SDL_AtomicAdd(&left, -1);
    }
}

static bool             some_left(void) { return (SDL_AtomicGet(&ticket) & NEXT_MASK) < parts; }

static int              work(void *unused)
{
    (void)unused;
    SDL_SetThreadPriority(SDL_THREAD_PRIORITY_HIGH);
    for (;;)
    {
        take_parts(true);
        for (int i = 0; i < AWAKE && !some_left(); ++i)
            SDL_CPUPauseInstruction();
        if (some_left())
            continue;
        SDL_AtomicAdd(&asleep, 1);
        if (!some_left())
            SDL_SemWait(start);
    }
}

/* The last core is left to the rest: the sound, the system */
static void             open_threads(void)
{
    const int           wanted = SDL_clamp(SDL_GetCPUCount() - (SDL_GetCPUCount() > 2), 1, MOST_CORES);

    parts = wanted > 1 ? PC_MOST_PARTS : 1;
    SDL_AtomicSet(&ticket, parts);
    start = SDL_CreateSemaphore(0);
    for (count = 1; count < wanted; ++count)
    {
        SDL_Thread * const thread = SDL_CreateThread(work, "drawing", NULL);

        if (thread == NULL)
            break;
        SDL_DetachThread(thread);
    }
}

int                     pc_parallel_helped(void) { return works > 0 ? (int)(100LL * SDL_AtomicGet(&helped) / works / parts) : 0; }

void                    pc_parallel(pc_job to_do, const void *data)
{
    static unsigned int number = 0;

    if (count == 0)
        open_threads();
    job = to_do;
    what = data;
    SDL_AtomicSet(&left, parts - 1);
    SDL_AtomicSet(&ticket, (int)(++number << NEXT_BITS) + 1);      // (the first part is for this core)
    if (parts > 1)
        for (int sleepers = SDL_AtomicSet(&asleep, 0); sleepers > 0; --sleepers)
            SDL_SemPost(start);
    to_do(0, parts, data);
    take_parts(false);
    ++works;
    while (SDL_AtomicGet(&left) > 0)
        SDL_CPUPauseInstruction();
}
