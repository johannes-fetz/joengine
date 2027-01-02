/** @file pc_system.c
 *  @brief What the program asks of Linux or of a Mac: memory at given addresses, a stack among them, a crash told, the
 *  clock, the files of the saves (pc/windows/pc_system.c: the same, of Windows)
 */
#define _GNU_SOURCE         // (Linux: the registers in a signal)
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <libgen.h>
#include <pthread.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#ifdef __APPLE__
# include <mach-o/dyld.h>
# include <mach-o/getsect.h>
# include <mach-o/ldsyms.h>    // (_mh_execute_header: where the program is)
# define _XOPEN_SOURCE  // (ucontext.h asks for it)
# include <ucontext.h>
#else
# include <ucontext.h>
#endif
#include "../pc_internal.h"

/* A variable of the program's own, to tell what's the program's (Compiler/COMMON/jo_pc_addresses.py) */
char                    pc_anchor;

/* Where a stopped program was: its counter and its stack */
#if defined(__APPLE__) && defined(__arm64__)
# define COUNTER(C)     ((size_t)(C)->uc_mcontext->__ss.__pc)
# define STACK_NOW(C)   ((size_t)(C)->uc_mcontext->__ss.__sp)
#elif defined(__APPLE__) && defined(__x86_64__)
# define COUNTER(C)     ((size_t)(C)->uc_mcontext->__ss.__rip)
# define STACK_NOW(C)   ((size_t)(C)->uc_mcontext->__ss.__rsp)
#elif defined(__linux__) && defined(__x86_64__)
# define COUNTER(C)     ((size_t)(C)->uc_mcontext.gregs[REG_RIP])
# define STACK_NOW(C)   ((size_t)(C)->uc_mcontext.gregs[REG_RSP])
#else
# error "The PC build: Linux on Intel's or AMD's processors (the Steam Deck's too), or a Mac"
#endif

/* The program's code, from and to */
static void             program_code(size_t *from, size_t *to)
{
#ifdef __APPLE__
    unsigned long       size = 0;

    *from = (size_t)getsegmentdata(&_mh_execute_header, "__TEXT", &size);
    *to = *from + size;
#else
    extern char         __executable_start[], etext[];

    *from = (size_t)__executable_start;
    *to = (size_t)etext;
#endif
}

/* For addr2line (Linux: the program is always at the same address), or a Mac's "atos -o PROGRAM -l FROM ADDRESS", as a Mac
   puts it somewhere else each time */
static void             say_where_it_is(void)
{
    size_t              from, to;

    program_code(&from, &to);
    fprintf(stderr, " (the program: at %p)\n", (void *)from);
}

_Bool                   pc_system_map(unsigned int address, unsigned int size)
{
    void * const        at = (void *)((size_t)PC_WINDOW << 32 | address);
    /* (asked, not ordered with MAP_FIXED: that would put it over something there already. Taken, it's given elsewhere) */
    void * const        given = mmap(at, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);

    if (given == at)
        return true;
    fprintf(stderr, "PC: asked for %p, was given %p\n", at, given);
    if (given != MAP_FAILED)
        munmap(given, size);
    return false;
}

/*
** The stack. jo keeps addresses in 32 bits, those of local variables too, and the system puts the stack somewhere else
** altogether (Linux: at the top of the memory). So the program runs on another one, a piece of memory of our own: the same
** thread, its stack pointer moved. jo's main() is called pc_game_main here (Compiler/COMMON/jo_pc.py: -Dmain=pc_game_main)
*/
#define STACK           0x10000000u
#define STACK_SIZE      0x800000u       // 8 MB, as the systems' own
#define SECOND_STACK_SIZE 0x100000u

extern int              pc_game_main(void);
static int              count;
static char             **values;

/* (it never goes back to the first stack: a game given back by pc_state.c has no way to it) */
static void             on_our_stack(void)
{
    pc_machine_start(count, values);
    exit(pc_game_main());
}

char                    *pc_stack_now;
char                    *pc_system_stack_start(void) { return (char *)((size_t)PC_WINDOW << 32 | STACK); }
char                    *pc_system_stack_end(void) { return pc_system_stack_start() + STACK_SIZE; }

/* Calls it with the stack pointer at `top`, then puts it back. The old one waits in a register that a called function gives
   back as it was; all those that it may change are named, so the compiler keeps nothing in them */
static __attribute__((noinline)) void call_on(size_t top, void (*function)(void))
{
#ifdef __x86_64__
    __asm__ volatile ("movq %%rsp, %%rbx\n\tmovq %0, %%rsp\n\tcallq *%1\n\tmovq %%rbx, %%rsp"
                      : "+r" (top), "+r" (function) :
                      : "rbx", "rax", "rcx", "rdx", "rsi", "rdi", "r8", "r9", "r10", "r11", "memory", "cc",
                        "xmm0", "xmm1", "xmm2", "xmm3", "xmm4", "xmm5", "xmm6", "xmm7", "xmm8", "xmm9", "xmm10", "xmm11",
                        "xmm12", "xmm13", "xmm14", "xmm15");
#else
    __asm__ volatile ("mov x19, sp\n\tmov sp, %0\n\tblr %1\n\tmov sp, x19"
                      : "+r" (top), "+r" (function) :
                      : "x19", "x0", "x1", "x2", "x3", "x4", "x5", "x6", "x7", "x8", "x9", "x10", "x11", "x12", "x13", "x14",
                        "x15", "x16", "x17", "x30", "memory", "cc",
                        "v0", "v1", "v2", "v3", "v4", "v5", "v6", "v7", "v8", "v9", "v10", "v11", "v12", "v13", "v14", "v15",
                        "v16", "v17", "v18", "v19", "v20", "v21", "v22", "v23", "v24", "v25", "v26", "v27", "v28", "v29",
                        "v30", "v31");
#endif
}

#define ASIDE_SIZE      0x100000u

/* (128: what a function may have under its stack pointer without saying it) */
__attribute__((noinline)) _Bool pc_system_aside(void (*work)(void))
{
#ifdef __x86_64__
    static char         aside[ASIDE_SIZE] __attribute__((aligned(16)));
    char                *top = aside + sizeof(aside);

    __asm__ volatile ("subq $128, %%rsp\n\tpushq %%rbp\n\tmovq %%rsp, %2\n\tmovq %0, %%rsp\n\tcallq *%1\n\t"
                      "movq %2, %%rsp\n\tpopq %%rbp\n\taddq $128, %%rsp"
                      : "+a" (top), "+d" (work), "+m" (pc_stack_now) :
                      : "rbx", "rcx", "rsi", "rdi", "r8", "r9", "r10", "r11", "r12", "r13", "r14", "r15", "memory", "cc",
                        "xmm0", "xmm1", "xmm2", "xmm3", "xmm4", "xmm5", "xmm6", "xmm7", "xmm8", "xmm9", "xmm10", "xmm11",
                        "xmm12", "xmm13", "xmm14", "xmm15");
    return true;
#else
    (void)work;
    return false;
#endif
}

/* The second stack: of the jobs of the slave CPU (pc_slave.c) */
void                    pc_system_change(void (*second)(void))
{
    static unsigned char stack[SECOND_STACK_SIZE] __attribute__((aligned(16)));
    static ucontext_t   runs[2];
    static int          now = 0;
    static bool         started = false;
    const int           before = now;

    if (!started)
    {
        started = true;
        getcontext(&runs[1]);
        runs[1].uc_stack.ss_sp = stack;
        runs[1].uc_stack.ss_size = sizeof(stack);
        runs[1].uc_link = NULL;
        makecontext(&runs[1], second, 0);
    }
    now = !before;
    swapcontext(&runs[before], &runs[!before]);
}

/* The gamepad's motors stop by themselves: SDL can't be called from here, but it gives them a time (pc/sdl) */
static void             on_crash(int signal_number, siginfo_t *info, void *context)
{
    fprintf(stderr, "PC: CRASH, signal %d at %p, address %p (VBLANK %u)", signal_number,
            (void *)COUNTER((const ucontext_t *)context), info->si_addr, pc_vblanks);
    say_where_it_is();
    _exit(3);
}

static void __attribute__((constructor(101))) memories(void)  // (101: the first ones, before a C++ game's global objects)
{
    pc_machine_memories();
}

int                     main(int argc, char **argv)
{
    static char         crash_stack[65536];     // (its own: the crash can be a stack that's full)
    const stack_t       other = {.ss_sp = crash_stack, .ss_size = sizeof(crash_stack)};
    struct sigaction    a = {.sa_sigaction = on_crash, .sa_flags = SA_SIGINFO | SA_ONSTACK};

    sigaltstack(&other, NULL);
    sigaction(SIGSEGV, &a, NULL);
    sigaction(SIGBUS, &a, NULL);
    sigaction(SIGILL, &a, NULL);
    sigaction(SIGFPE, &a, NULL);
    if (!pc_system_map(STACK, STACK_SIZE))
    {
        fprintf(stderr, "PC: no memory where the stack has to be\n");
        return 1;
    }
    /* (its end: a crash, not something else written over. 16 KB: a page of an Apple processor) */
    mprotect((void *)((size_t)PC_WINDOW << 32 | STACK), 16384, PROT_NONE);
    count = argc;
    values = argv;
    call_on(((size_t)PC_WINDOW << 32 | STACK) + STACK_SIZE, on_our_stack);
    return 0;
}

/* Hidden runs: no VBLANK for 3 seconds, so a loop waits for hardware that isn't imitated. Says where: the program's
   counter, and what looks like return addresses on its stack */
static pthread_t        program_thread;

static void             on_stuck(int signal_number, siginfo_t *info, void *context)
{
    const ucontext_t    *c = context;
    const size_t        *stack = (const size_t *)STACK_NOW(c);
    const size_t        end = ((size_t)PC_WINDOW << 32 | STACK) + STACK_SIZE;
    size_t              from, to;

    (void)signal_number;
    (void)info;
    program_code(&from, &to);
    fprintf(stderr, "PC: STUCK after VBLANK %u: %p", pc_vblanks, (void *)COUNTER(c));
    for (int i = 0, n = 0; i < 400 && n < 12 && (size_t)&stack[i] < end; ++i)
        if (stack[i] > from + 0x1000 && stack[i] < to && ++n)
            fprintf(stderr, " %p", (void *)stack[i]);
    say_where_it_is();
    _exit(4);
}

static void             *watch(void *unused)
{
    unsigned int        before;

    for (;;)
    {
        before = pc_vblanks;
        sleep(3);
        if (pc_vblanks == before)
            pthread_kill(program_thread, SIGUSR1);
    }
    return unused;
}

void                    pc_system_watch(void)
{
    struct sigaction    a = {.sa_sigaction = on_stuck, .sa_flags = SA_SIGINFO | SA_ONSTACK};
    pthread_t           t;

    program_thread = pthread_self();
    sigaction(SIGUSR1, &a, NULL);
    pthread_create(&t, NULL, watch, NULL);
}

void                    pc_system_clock(int now[7])
{
    const time_t        seconds = time(NULL);
    struct tm           t;

    localtime_r(&seconds, &t);
    now[0] = t.tm_year + 1900;
    now[1] = t.tm_mon + 1;
    now[2] = t.tm_mday;
    now[3] = t.tm_wday;
    now[4] = t.tm_hour;
    now[5] = t.tm_min;
    now[6] = t.tm_sec;
}

double                  pc_milliseconds(void)
{
    struct timespec     t;

    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec * 1000 + (double)t.tv_nsec / 1e6;
}

void                    pc_sleep_1ms(void)
{
    const struct timespec t = {0, 1000000};

    nanosleep(&t, NULL);
}

/* The game writes the sound's keys while the sound card's thread makes the sound */
static pthread_mutex_t  sound = PTHREAD_MUTEX_INITIALIZER;

void                    pc_audio_lock(void) { pthread_mutex_lock(&sound); }
void                    pc_audio_unlock(void) { pthread_mutex_unlock(&sound); }

/*
** The saves
*/

/* The program's own path (empty: not known) */
void                    pc_system_program(char path[PC_PATH])
{
#ifdef __APPLE__
    uint32_t            size = PC_PATH;

    if (_NSGetExecutablePath(path, &size) != 0)
        path[0] = 0;
#else
    const ssize_t       n = readlink("/proc/self/exe", path, PC_PATH - 1);

    path[n > 0 ? n : 0] = 0;
#endif
}

void                    pc_system_beside(const char *name, char path[PC_PATH])
{
    char                program[PC_PATH];
    int                 length;

    pc_system_program(program);
    length = snprintf(path, PC_PATH, "%s/%s", dirname(program), name);  // (not known: ".", the current folder)
    if (length < 0 || length >= PC_PATH)
        path[0] = 0;
}

/* Where programs keep a user's data (Linux: $XDG_DATA_HOME, else ~/.local/share; a Mac: ~/Library/Application Support), then
   the program's name (not its folder: Steam deletes that one with the game) */
void                    pc_system_warm_card(void) { }

double                  pc_system_age(void) { return 0; }

void                    pc_system_start_again(unsigned int address, char *who, int room) { snprintf(who, (size_t)room, "%08X", address); }

void                    pc_system_saves(const char *asked, char folder[PC_PATH])
{
    const char          *home = getenv("HOME");
    char                program[PC_PATH];
    int                 length = -1;

    pc_system_program(program);

    if (asked != NULL)
        length = snprintf(folder, PC_PATH, "%s", asked);
    else if (program[0] != 0)
    {
#ifdef __APPLE__
        if (home != NULL && home[0] == '/')
            length = snprintf(folder, PC_PATH, "%s/Library/Application Support/%s", home, basename(program));
#else
        const char      *data = getenv("XDG_DATA_HOME");

        if (data != NULL && data[0] == '/')
            length = snprintf(folder, PC_PATH, "%s/%s", data, basename(program));
        else if (home != NULL && home[0] == '/')
            length = snprintf(folder, PC_PATH, "%s/.local/share/%s", home, basename(program));
#endif
    }
    if (length < 0 || length >= PC_PATH)
        folder[0] = 0;
}

FILE                    *pc_file_open(const char *path, const char *mode)
{
    return fopen(path, mode);
}

_Bool                   pc_file_seek(FILE *f, long long at, int from) { return fseeko(f, (off_t)at, from) == 0; }
long long               pc_file_place(FILE *f) { return (long long)ftello(f); }

_Bool                   pc_file_to_disk(FILE *f)
{
    if (fflush(f) != 0)
        return false;
#ifdef F_FULLFSYNC
    if (fcntl(fileno(f), F_FULLFSYNC) == 0)     // (a Mac's fsync() stops at the disk's own memory)
        return true;
#endif
    return fsync(fileno(f)) == 0;
}

_Bool                   pc_file_replace(const char *from, const char *to)
{
    char                folder[PC_PATH * 2];
    FILE                *f;

    if (rename(from, to) != 0)
        return false;
    /* (the new name is in the folder: that's to be written on the disk too) */
    snprintf(folder, sizeof(folder), "%s", to);
    f = fopen(dirname(folder), "r");
    if (f != NULL)
    {
        fsync(fileno(f));
        fclose(f);
    }
    return true;
}

_Bool                   pc_file_delete(const char *path)
{
    return unlink(path) == 0 || errno == ENOENT;
}

/* (and those above it: a new user has no ~/.local/share yet) */
void                    pc_folder_make(const char *path)
{
    char                part[PC_PATH * 2];

    snprintf(part, sizeof(part), "%s", path);
    for (char *p = part + 1; *p != 0; ++p)
        if (*p == '/')
        {
            *p = 0;
            mkdir(part, 0700);
            *p = '/';
        }
    mkdir(part, 0700);
}

void                    pc_folder_list(const char *path, void (*each)(const char *name))
{
    DIR                 *d = opendir(path);
    const struct dirent *found;

    if (d == NULL)
        return;     // (none yet)
    while ((found = readdir(d)) != NULL)
        each(found->d_name);
    closedir(d);
}
