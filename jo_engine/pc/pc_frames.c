/** @file pc_frames.c
 *  @brief The rhythm of the frames, --timing, the pictures written on the disk (any system)
 */
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pc_internal.h"

static void             wait_until(double when)
{
    double              left;

    while ((left = when - pc_milliseconds()) > 0)
        if (left > 2)
            pc_sleep_1ms();
}

/* --timing: the milliseconds from a frame to the next, and those of work in it */
#define TIMED           36000
static float            gaps[TIMED], work[TIMED];
static int              timed = 0;

/* The next frame. A screen of 60 Hz or more gives its rhythm: each picture is shown at one of its refreshes. With a clock of our own,
   however exact, the two drift apart, and now and then a picture is shown twice or never (a judder). The game runs at 60: on a screen of
   100 Hz, its frames have 2, 2 and 1 refreshes, each with what moves where it is at that time (pc_between.c). A slower screen, or one
   that gives no rhythm: our clock */
#define VBLANKS         60              // a second
#define FRAME           (1000.0 / VBLANKS)      // ms
static double           last = 0;       // when the last one started
static _Bool            follow = false, held = false;       // held: a picture waits to be shown
int                     pc_frame_refresh = VBLANKS;

/* The number that a system gives can be cut: 59 for 59.94, 143 for 143.86 */
int                     pc_frame_refresh_of(int refresh)
{
    static const short  usual[] = {60, 75, 90, 100, 120, 144, 165, 180, 200, PC_MOST_REFRESH};

    for (size_t i = 0; i < sizeof(usual) / sizeof(*usual); ++i)
        if (refresh >= usual[i] - 1 && refresh <= usual[i] + 1)
            return usual[i];
    return refresh < VBLANKS ? VBLANKS : refresh > PC_MOST_REFRESH ? PC_MOST_REFRESH : refresh;
}

static unsigned long long first_refresh(unsigned int vblank)
{
    return ((unsigned long long)vblank * (unsigned int)pc_frame_refresh + VBLANKS - 1) / VBLANKS;
}

int                     pc_frame_pictures(unsigned int vblank) { return (int)(first_refresh(vblank + 1) - first_refresh(vblank)); }

double                  pc_frame_picture_time(unsigned int vblank, int number)
{
    return (double)((first_refresh(vblank) + (unsigned int)number) * VBLANKS) / pc_frame_refresh - vblank;
}

/* More pictures than frames is only a comfort: when this computer hasn't the time, one for each, for a while, twice longer each time */
#define FORGIVEN        1.05
#define MOST_LAG        100.0   // ms
#define MOST_AT_ONCE    30.0    // (a loading)
#define FIRST_REST      120     // frames
#define LONGEST_REST    100000

static _Bool            has_time(double gap, double expected)
{
    static double       lag = 0;
    const double        more = gap - expected * FORGIVEN;

    lag += more > MOST_AT_ONCE ? MOST_AT_ONCE : more;
    if (lag < 0)
        lag = 0;
    if (lag < MOST_LAG)
        return true;
    lag = 0;
    return false;
}

void                    pc_frame_picture(int number)
{
    if (follow)
        pc_window_present();
    else if (held)
    {
        wait_until(last + FRAME * pc_frame_picture_time(pc_vblanks, number - 1));
        pc_window_present();
    }
    held = true;
}

double                  pc_frame_started(void)
{
    return last;
}

#define UNEVEN          3.7             // ms
#define DIDNT_WAIT      0.78            // (of the time that it should take)
static int              uneven = 0;

void                    pc_frame_wait(void)
{
    static _Bool        asked_screen = false, synced = false;
    static int          rest = 0, next_rest = FIRST_REST;
    const double        asked = pc_milliseconds();
    const unsigned int  ended = pc_vblanks - 1;
    double              now, expected = FRAME;

    if (!asked_screen || synced != pc_set.vsync)
    {
        asked_screen = true;
        synced = pc_set.vsync;
        follow = pc_window_follows(rest == 0, &pc_frame_refresh);
        last = asked;
    }
    if (held && !follow && asked < last + FRAME)
    {
        wait_until(last + FRAME * pc_frame_picture_time(ended, pc_frame_pictures(ended) - 1));
        pc_window_present();
    }
    held = false;
    if (follow)
    {
        expected = 1000.0 * pc_frame_pictures(ended) / pc_frame_refresh;
        pc_window_wait_screen(expected);
        now = pc_milliseconds();
        if (now - last < expected * DIDNT_WAIT)    // (another way of showing windows)
            wait_until(last + expected);
        now = pc_milliseconds();
    }
    else
    {
        wait_until(last + FRAME);
        now = pc_milliseconds();
        if (now - (last + FRAME) < 4)     // (a little late: the next one is on time all the same)
            now = last + FRAME;
    }
    if (pc_frame_refresh > VBLANKS && !has_time(now - last, expected))
    {
        rest = next_rest;
        next_rest = next_rest < LONGEST_REST ? next_rest * 2 : next_rest;
        asked_screen = false;
    }
    else if (rest > 0 && --rest == 0)
        asked_screen = false;
    if (timed < TIMED)
    {
        uneven += now - last < expected - UNEVEN || now - last > expected + UNEVEN;
        gaps[timed] = (float)(now - last);
        work[timed++] = (float)(asked - last);
    }
    last = now;
}

static int              by_size(const void *a, const void *b)
{
    const float         x = *(const float *)a, y = *(const float *)b;

    return x < y ? -1 : x > y;
}

static struct { double all; unsigned int count; } parts[PC_PARTS];

void                    pc_part_done(pc_part part, double started)
{
    parts[part].all += pc_milliseconds() - started;
    ++parts[part].count;
}

const char              *pc_part_times(void)
{
    static const char * const names[PC_PARTS] = {"commands", "sprites", "screens", "card", "(send", "wait)", "window"};
    static char         text[128];
    int                 length = 0;

    for (int i = 0; i < PC_PARTS; ++i)
        length += snprintf(text + length, sizeof(text) - (size_t)length, "%s%s %.2f", i > 0 ? ", " : "", names[i], parts[i].count > 0 ? parts[i].all / parts[i].count : 0);
    return text;
}

/* --timing. Uneven: a frame shown for more or less than the refreshes that it should have */
void                    pc_frame_timing(void)
{
    const char * const  card = pc_card_times();

    if (*card != 0)
        fprintf(stderr, "PC: the card, for a picture (ms): %s\n", card);
    fprintf(stderr, "PC: the processor, each time (ms): %s\n", pc_part_times());
    if (timed < 100)
        return;
    qsort(gaps, (size_t)timed, sizeof(*gaps), by_size);
    qsort(work, (size_t)timed, sizeof(*work), by_size);
    fprintf(stderr, "PC: %d frames, %d uneven, on a screen of %d Hz. From one to the next: %.2f ms, 1 in 100 over %.2f, "
            "longest %.2f. Work: %.2f, 1 in 100 over %.2f, longest %.2f\n", timed, uneven, pc_frame_refresh, gaps[timed / 2],
            gaps[timed - 1 - timed / 100], gaps[timed - 1], work[timed / 2], work[timed - 1 - timed / 100], work[timed - 1]);
}

static char             start_times[512] = "";

void                    pc_start_done(const char *what)
{
    static double       last = -1;
    const double        now = pc_milliseconds();
    const size_t        length = strlen(start_times);

    snprintf(start_times + length, sizeof(start_times) - length, "%s%s %.0f", length > 0 ? ", " : "", what, last < 0 ? pc_system_age() : now - last);
    last = now;
}

const char              *pc_start_times(void) { return start_times; }

void                    pc_write_bmp(const char *file, const unsigned int *picture, int width, int height)
{
    /* The two headers of a .bmp, 54 bytes as 16 bits values: its size, where the picture starts, then the picture's width,
       height (less than 0: from the top) and bits a pixel */
    const unsigned int  bytes = (unsigned int)(width * height) * 4, size = 54 + bytes, down = (unsigned int)-height;
    const unsigned short head[27] = {0x4D42, (unsigned short)size, (unsigned short)(size >> 16), 0, 0, 54, 0, 40, 0,
                                     (unsigned short)width, 0, (unsigned short)down, (unsigned short)(down >> 16), 1, 32};
    FILE                *f = fopen(file, "wb");

    if (f == NULL)
    {
        fprintf(stderr, "PC: can't write %s\n", file);
        return;
    }
    fwrite(head, sizeof(head), 1, f);
    fwrite(picture, 1, bytes, f);
    fclose(f);
}
