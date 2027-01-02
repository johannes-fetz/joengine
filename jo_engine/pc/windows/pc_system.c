/** @file pc_system.c
 *  @brief What the program asks of Windows: memory at given addresses, a crash told, the clock, the files of the saves
 *  (pc/posix/pc_system.c: the same, of Linux and of a Mac)
 *
 *  Paths are UTF-8 between the files of pc/, and Windows' own 16 bits characters only here.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shlobj.h>
#include <io.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../pc_internal.h"

/* All the memories of the Saturn, from 0x06000000 to 0x26000000, are in the program itself: Windows puts it there before anything else, no
   driver nor antivirus can have taken their place. The program starts at PROGRAM_START, and all the rest of it is smaller than what is left
   before 0x05800000 (see pc_whole_address()): wherever this is in it, it goes over them all. (Compiler/COMMON/jo_pc.py knows these numbers, and checks that) */
#define PROGRAM_START   0x00400000u
#define MEMORIES_END    0x26000000u
static unsigned char    saturn[MEMORIES_END - PROGRAM_START];

_Bool                   pc_system_map(unsigned int address, unsigned int size)
{
    void * const        at = (void *)(size_t)address;

    if ((size_t)address >= (size_t)saturn && (size_t)address + size <= (size_t)saturn + sizeof(saturn))
        return true;
    return VirtualAlloc(at, size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE) == at;
}

/* One of the memories that aren't in the program was taken (see above): started again, it is most often free. Which one, and by what, is
   told if it never is */
#define TRIES           L"JO_PC_TRIES"
#define MOST_TRIES      8

void                    pc_system_start_again(unsigned int address, char *who, int room)
{
    wchar_t             text[8] = L"0";
    STARTUPINFOW        how = {.cb = sizeof(how)};
    PROCESS_INFORMATION made;
    MEMORY_BASIC_INFORMATION there;
    char                file[MAX_PATH] = "";
    int                 tries;

    GetEnvironmentVariableW(TRIES, text, 8);
    tries = _wtoi(text) + 1;
    swprintf(text, 8, L"%d", tries);
    if (tries <= MOST_TRIES && SetEnvironmentVariableW(TRIES, text) && CreateProcessW(NULL, GetCommandLineW(), NULL, NULL, TRUE, 0, NULL, NULL, &how, &made))
    {
        AllowSetForegroundWindow(made.dwProcessId);
        WaitForSingleObject(made.hProcess, INFINITE);
        DWORD           code = 0;

        GetExitCodeProcess(made.hProcess, &code);
        ExitProcess(code);
    }
    if (VirtualQuery((void *)(size_t)address, &there, sizeof(there)) != 0 && there.Type == MEM_IMAGE)
        GetModuleFileNameA((HMODULE)there.AllocationBase, file, MAX_PATH);
    snprintf(who, (size_t)room, "%08X, by %s", address, file[0] != 0 ? file : "another program");
}

static bool             silent = false;     // a hidden run: no box, nobody would close it

/* A computer with two graphics cards gives the slow one to a program, unless it asks so for the other */
__declspec(dllexport) DWORD NvOptimusEnablement = 1;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;

/* A crash: where, for addr2line (the program is always at the same address). In a box too: a window that closes says nothing */
static LONG WINAPI      on_crash(EXCEPTION_POINTERS *e)
{
    const EXCEPTION_RECORD *r = e->ExceptionRecord;
    char                text[PC_PATH], access[64] = "";

    if (r->ExceptionCode == EXCEPTION_ACCESS_VIOLATION)
        snprintf(access, sizeof(access), ", %s %p", r->ExceptionInformation[0] ? "writing" : "reading", (void *)r->ExceptionInformation[1]);
    snprintf(text, sizeof(text), "CRASH %08lX at %p%s (VBLANK %u)", r->ExceptionCode, r->ExceptionAddress, access, pc_vblanks);
    fprintf(stderr, "PC: %s\n", text);
    pc_gamepad_stop();
    if (!silent)
        MessageBoxA(NULL, text, pc_title, MB_OK | MB_ICONERROR | MB_TASKMODAL);
    ExitProcess(3);
}

/* Hidden runs: no VBLANK for 3 seconds, so a loop waits for hardware that isn't imitated */
#define WATCH_MS        3000
static DWORD WINAPI     watch(void *unused)
{
    unsigned int before;

    (void)unused;
    do
    {
        before = pc_vblanks;
        Sleep(WATCH_MS);
    } while (pc_vblanks != before);
    fprintf(stderr, "PC: STUCK after VBLANK %u\n", pc_vblanks);
    ExitProcess(4);
}

void                    pc_system_watch(void)
{
    silent = true;
    CreateThread(NULL, 0, watch, NULL, 0, NULL);
}

/* The program has no console of its own (linked with -mwindows): a player would have a black window beside the game.
   Started from one, what it writes goes there; written to a file or read by another program, it goes there already */
static void             use_console(void)
{
    if (GetFileType(GetStdHandle(STD_ERROR_HANDLE)) != FILE_TYPE_UNKNOWN || !AttachConsole(ATTACH_PARENT_PROCESS))
        return;
    freopen("CONOUT$", "w", stdout);
    freopen("CONOUT$", "w", stderr);
}

/* Before main() */
static void __attribute__((constructor(101))) start(void)   // (101: the first ones, before a C++ game's global objects)
{
    pc_machine_memories();
    use_console();
    SetUnhandledExceptionFilter(on_crash);
    pc_machine_start(__argc, __argv);
}

void                    pc_system_clock(int now[7])
{
    SYSTEMTIME          t;

    GetLocalTime(&t);
    now[0] = t.wYear;
    now[1] = t.wMonth;
    now[2] = t.wDay;
    now[3] = t.wDayOfWeek;
    now[4] = t.wHour;
    now[5] = t.wMinute;
    now[6] = t.wSecond;
}

double                  pc_milliseconds(void)
{
    LARGE_INTEGER       now, second;

    QueryPerformanceFrequency(&second);
    QueryPerformanceCounter(&now);
    return now.QuadPart * 1000.0 / second.QuadPart;
}

void                    pc_sleep_1ms(void)
{
    Sleep(1);
}

/* The game writes the sounds while the sound card's thread makes them (statically ready: used before any other start) */
static SRWLOCK          sound = SRWLOCK_INIT;

void                    pc_audio_lock(void) { AcquireSRWLockExclusive(&sound); }
void                    pc_audio_unlock(void) { ReleaseSRWLockExclusive(&sound); }

/*
** The saves
*/
static bool             wide(const char *path, wchar_t *out, int room)
{
    return MultiByteToWideChar(CP_UTF8, 0, path, -1, out, room) != 0;
}

void                    pc_system_program(char path[PC_PATH])
{
    wchar_t             program[PC_PATH];
    const DWORD         n = GetModuleFileNameW(NULL, program, PC_PATH);

    if (n == 0 || n >= PC_PATH || WideCharToMultiByte(CP_UTF8, 0, program, -1, path, PC_PATH, NULL, NULL) == 0)
        path[0] = 0;
}

void                    pc_system_beside(const char *name, char path[PC_PATH])
{
    wchar_t             program[PC_PATH];
    const DWORD         n = GetModuleFileNameW(NULL, program, PC_PATH);
    size_t              length;

    path[0] = 0;
    if (n == 0 || n >= PC_PATH)
        return;
    wcsrchr(program, L'\\')[1] = 0;
    if (WideCharToMultiByte(CP_UTF8, 0, program, -1, path, PC_PATH, NULL, NULL) == 0)
        path[0] = 0;
    length = strlen(path);
    if (snprintf(path + length, PC_PATH - length, "%s", name) >= (int)(PC_PATH - length))
        path[0] = 0;
}

/* Windows' folder for them, then the program's name (not its folder: Steam deletes that one with the game) */
/* (the times of the system: 100 ns) */
/* The driver of the card takes a part of a second to be loaded, at the first window that asks for it: a small one never shown, in a
   thread. Nothing waits for it, nothing depends on it */
typedef HGLRC (WINAPI *make_context)(HDC);
typedef BOOL (WINAPI *end_context)(HGLRC);

static DWORD WINAPI     warm(LPVOID unused)
{
    const PIXELFORMATDESCRIPTOR wanted = {.nSize = sizeof(wanted), .nVersion = 1, .dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER,
                                          .iPixelType = PFD_TYPE_RGBA, .cColorBits = 32};
    const HMODULE       library = LoadLibraryA("opengl32.dll");
    const make_context  make = library != NULL ? (make_context)(void *)GetProcAddress(library, "wglCreateContext") : NULL;
    const end_context   end = library != NULL ? (end_context)(void *)GetProcAddress(library, "wglDeleteContext") : NULL;
    const HWND          window = make != NULL && end != NULL ? CreateWindowExA(0, "STATIC", "", WS_POPUP, 0, 0, 1, 1, NULL, NULL, NULL, NULL) : NULL;
    const HDC           place = window != NULL ? GetDC(window) : NULL;

    (void)unused;
    if (place != NULL && SetPixelFormat(place, ChoosePixelFormat(place, &wanted), &wanted))
    {
        const HGLRC     context = make(place);

        if (context != NULL)
            end(context);
    }
    if (place != NULL)
        ReleaseDC(window, place);
    if (window != NULL)
        DestroyWindow(window);
    return 0;
}

void                    pc_system_warm_card(void)
{
    const HANDLE        thread = CreateThread(NULL, 0, warm, NULL, 0, NULL);

    if (thread != NULL)
        CloseHandle(thread);
}

double                  pc_system_age(void)
{
    FILETIME            made, unused[3], now;

    if (!GetProcessTimes(GetCurrentProcess(), &made, &unused[0], &unused[1], &unused[2]))
        return 0;
    GetSystemTimeAsFileTime(&now);
    return (double)(((ULONGLONG)now.dwHighDateTime << 32 | now.dwLowDateTime) - ((ULONGLONG)made.dwHighDateTime << 32 | made.dwLowDateTime)) / 10000;
}

void                    pc_system_saves(const char *asked, char folder[PC_PATH])
{
    static const GUID   saved_games = {0x4C5C32FF, 0xBB9D, 0x43B0, {0xB5, 0xB4, 0x2D, 0x72, 0xE5, 0x4E, 0xAA, 0xA4}};
    wchar_t             path[MAX_PATH] = L"", program[MAX_PATH], *name, *dot;
    PWSTR               games = NULL;

    if (asked != NULL)
        MultiByteToWideChar(CP_ACP, 0, asked, -1, path, MAX_PATH);
    else if (SUCCEEDED(SHGetKnownFolderPath(&saved_games, KF_FLAG_CREATE, NULL, &games)))
    {
        GetModuleFileNameW(NULL, program, MAX_PATH);
        name = wcsrchr(program, L'\\') + 1;
        dot = wcsrchr(name, L'.');
        if (dot != NULL)
            *dot = 0;
        if (wcslen(games) + wcslen(name) < MAX_PATH - 60)   // (room for the save's name after it)
            swprintf(path, MAX_PATH, L"%ls\\%ls", games, name);
        CoTaskMemFree(games);
    }
    if (WideCharToMultiByte(CP_UTF8, 0, path, -1, folder, PC_PATH, NULL, NULL) == 0)
        folder[0] = 0;
}

FILE                    *pc_file_open(const char *path, const char *mode)
{
    wchar_t             w[PC_PATH], m[8];

    return wide(path, w, PC_PATH) && wide(mode, m, 8) ? _wfopen(w, m) : NULL;
}

_Bool                   pc_file_seek(FILE *f, long long at, int from) { return _fseeki64(f, at, from) == 0; }
long long               pc_file_place(FILE *f) { return _ftelli64(f); }

_Bool                   pc_file_to_disk(FILE *f)
{
    return fflush(f) == 0 && _commit(_fileno(f)) == 0;
}

_Bool                   pc_file_replace(const char *from, const char *to)
{
    wchar_t             f[PC_PATH], t[PC_PATH];

    return wide(from, f, PC_PATH) && wide(to, t, PC_PATH) &&
           MoveFileExW(f, t, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
}

_Bool                   pc_file_delete(const char *path)
{
    wchar_t             w[PC_PATH];

    return wide(path, w, PC_PATH) &&
           (DeleteFileW(w) || GetLastError() == ERROR_FILE_NOT_FOUND || GetLastError() == ERROR_PATH_NOT_FOUND);
}

void                    pc_folder_make(const char *path)
{
    wchar_t             w[PC_PATH];

    if (wide(path, w, PC_PATH))
        CreateDirectoryW(w, NULL);
}

void                    pc_folder_list(const char *path, void (*each)(const char *name))
{
    char                all[PC_PATH + 2], name[MAX_PATH * 3];
    wchar_t             w[PC_PATH];
    WIN32_FIND_DATAW    found;
    HANDLE              h;

    snprintf(all, sizeof(all), "%s/*", path);
    if (!wide(all, w, PC_PATH) || (h = FindFirstFileW(w, &found)) == INVALID_HANDLE_VALUE)
        return;     // (none yet)
    do
        if (WideCharToMultiByte(CP_UTF8, 0, found.cFileName, -1, name, sizeof(name), NULL, NULL) != 0)
            each(name);
    while (FindNextFileW(h, &found));
    FindClose(h);
}

/* The stack of the game, always at the same place, among the memories of the Saturn that nothing uses: pc_state.c keeps it with the rest.
   Before it, a page that can't be written (its end: a crash, not something else written over), then the one of pc_system_aside().
   Windows wants to know where the stack is: in the block of the thread, as its own fibers have it */
#define STACK           0x10000000u
#define ASIDE_SIZE      0x100000u
#define STACK_SIZE      0x1000000u
#define PAGE            0x1000u
#define SHADOW          64              // bytes over the first call: the room it may use, and the alignment
#define STACK_FREED_FROM 0x1478         // in the block of the thread: DeallocationStack

extern int              pc_game_main(void);

char                    *pc_stack_now;
char                    *pc_system_stack_start(void) { return (char *)(size_t)(STACK + ASIDE_SIZE + PAGE); }
char                    *pc_system_stack_end(void) { return (char *)(size_t)(STACK + ASIDE_SIZE + STACK_SIZE); }

static void             on_our_stack(void) { exit(pc_game_main()); }

int                     main(void)
{
    NT_TIB * const      thread = (NT_TIB *)NtCurrentTeb();
    DWORD               before;

    VirtualProtect((void *)(size_t)(STACK + ASIDE_SIZE), PAGE, PAGE_NOACCESS, &before);
    thread->StackBase = pc_system_stack_end();
    thread->StackLimit = (void *)(size_t)STACK;
    *(void **)((char *)thread + STACK_FREED_FROM) = (void *)(size_t)STACK;
    __asm__ volatile ("movq %0, %%rsp\n\tcallq *%1" : : "r" (pc_system_stack_end() - SHADOW), "r" (on_our_stack) : "memory");
    __builtin_unreachable();
}

__attribute__((noinline)) _Bool pc_system_aside(void (*work)(void))
{
    char                *top = (char *)(size_t)(STACK + ASIDE_SIZE - SHADOW);

    __asm__ volatile ("pushq %%rbp\n\tmovq %%rsp, %2\n\tmovq %0, %%rsp\n\tcallq *%1\n\tmovq %2, %%rsp\n\tpopq %%rbp"
                      : "+a" (top), "+d" (work), "+m" (pc_stack_now) :
                      : "rbx", "rcx", "rsi", "rdi", "r8", "r9", "r10", "r11", "r12", "r13", "r14", "r15", "memory", "cc",
                        "xmm0", "xmm1", "xmm2", "xmm3", "xmm4", "xmm5", "xmm6", "xmm7", "xmm8", "xmm9", "xmm10", "xmm11",
                        "xmm12", "xmm13", "xmm14", "xmm15");
    return true;
}

/* The second stack: of the jobs of the slave CPU (pc_slave.c) */
#define SECOND_STACK_SIZE 0x100000u

static VOID CALLBACK    second_run(PVOID second)
{
    ((void (*)(void))second)();
}

void                    pc_system_change(void (*second)(void))
{
    static void         *runs[2] = {NULL, NULL};
    static int          now = 0;

    if (runs[0] == NULL)
    {
        runs[0] = ConvertThreadToFiberEx(NULL, FIBER_FLAG_FLOAT_SWITCH);
        runs[1] = CreateFiberEx(SECOND_STACK_SIZE, SECOND_STACK_SIZE, FIBER_FLAG_FLOAT_SWITCH, second_run, (void *)second);
    }
    now = !now;
    SwitchToFiber(runs[now]);
}
