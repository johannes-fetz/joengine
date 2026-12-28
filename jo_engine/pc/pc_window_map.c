/** @file pc_window_map.c
 *  @brief Where the picture goes in a window of any shape, and Enter that isn't always START
 *
 *  Nothing of a system here: the same for all of them, and tested without a window (pc/tests/test_gamepad_map.c)
 */
#include "pc_internal.h"

int                     pc_window_side(void)
{
    return pc_mode.side * PC_WIDTH / (pc_mode.width - 2 * pc_mode.side);
}

/* The biggest picture of a TV's shape (4 wide, 3 high) that fits, in the middle: a screen of today is wider, and stretched
   over it a turn of 90 degrees wouldn't look like one. What's left on two sides is black */
pc_place                pc_window_fit(int width, int height)
{
    pc_place            p = {0, 0, width, height};

    if ((long long)width * PC_HEIGHT > (long long)height * PC_WIDTH)
        p.width = (int)((long long)height * PC_WIDTH / PC_HEIGHT);
    else
        p.height = (int)((long long)width * PC_HEIGHT / PC_WIDTH);
    p.x = (width - p.width) / 2;
    p.y = (height - p.height) / 2;
    return p;
}

/* Enter is START, and Alt + Enter the full screen: not both, or the game would pause each time. Alt is often let go first:
   that same Enter, still held, isn't START either. used: kept from one call to the next, false at first */
_Bool                   pc_enter_is_start(_Bool enter, _Bool alt, _Bool *used)
{
    *used = enter && (alt || *used);
    return enter && !*used;
}
