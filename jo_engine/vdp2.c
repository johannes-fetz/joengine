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

/*
** INCLUDES
*/
#include <stdbool.h>
#include "jo/conf.h"
#include "jo/types.h"
#include "jo/sega_saturn.h"
#include "jo/smpc.h"
#include "jo/core.h"
#include "jo/tools.h"
#include "jo/malloc.h"
#include "jo/fs.h"
#include "jo/image.h"
#include "jo/colors.h"
#include "jo/vdp1_command_pipeline.h"
#include "jo/sprites.h"
#include "jo/vdp2.h"
#include "jo/math.h"
#include "jo/palette.h"
#include "jo/vdp2_malloc.h"
#include "jo/list.h"
#include "jo/3d.h"
#include "jo/tate.h"
#include "internal/core.h"
#include "internal/tools.h"
#include "internal/vdp1_command_pipeline.h"
#include "internal/vdp2_malloc.h"
#include "internal/vdp2.h"
#include "internal/sgl.h"

#ifdef JO_COMPILE_WITH_PRINTF_SUPPORT
void                                jo_init_nbg0_printf(void);
#endif
void                                jo_vdp2_malloc_init(void);

//NBG0
#ifndef JO_COMPILE_WITH_PRINTF_SUPPORT
static unsigned short               *nbg0_map = JO_NULL;
static unsigned char                *nbg0_cell = JO_NULL;
#endif
static int                          *nbg0_scroll_table = JO_NULL;
//NBG1
jo_color                            *__jo_vdp2_nbg1_bitmap = JO_NULL;
bool                                __jo_vdp2_nbg1_bitmap_reserved = false;
/** @brief Double buffer of the NBG1 bitmap (see jo_vdp2_enable_nbg1_double_buffer()): its 2 bitmaps (A0 and A1, B0 and
 *  B1) and the one displayed (__jo_vdp2_nbg1_bitmap: the one drawn) */
static jo_color                     *nbg1_pages[2] = {JO_NULL, JO_NULL};
static unsigned int                 nbg1_shown_page = 0;
/** @brief The swap of jo_vdp2_swap_nbg1_bitmap() waiting for its image: the frame (__jo_vdp1_frame_tag()), or the next
 *  VBLANK (out of the frames of jo_core_run()) */
volatile bool                       __jo_vdp2_nbg1_swapping = false;
static unsigned int                 nbg1_swap_tag = 0;
static bool                         nbg1_swap_in_frame = false;
static volatile unsigned int        nbg1_swap_vblank = 0;
static unsigned short               *nbg1_map = JO_NULL;
static unsigned char                *nbg1_cell = JO_NULL;
static int                          *nbg1_scroll_table = JO_NULL;
/** @brief The tables of jo_vdp2_next_nbg1_line_scroll_xy(), the one of the current frame */
static int                          *nbg1_frame_tables = JO_NULL;
static int                          nbg1_frame_table = 0;
static int                          *nbg1_vertical_cell_scroll_table = JO_NULL;
/** @brief The tables of jo_vdp2_set_column_scroll() (NBG0), the one of the last frame */
static int                          *nbg0_column_tables = JO_NULL;
static int                          nbg0_column_table = 0;
//NBG2
static unsigned short               *nbg2_map = JO_NULL;
static unsigned char                *nbg2_cell = JO_NULL;
//NBG3
static unsigned short               *nbg3_map = JO_NULL;
static unsigned char                *nbg3_cell = JO_NULL;
#ifndef JO_COMPILE_WITH_PRINTF_SUPPORT
/** @brief The font of a text in NBG2 or NBG3 (jo_vdp2_set_nbg2_8bits_font()) */
typedef struct
{
    char                            *mapping;
    unsigned short                  palette_offset;
    int                             map_offset;
}                                   jo_vdp2_font;
static jo_vdp2_font                 nbg2_font = {JO_NULL, 0, 0};
static jo_vdp2_font                 nbg3_font = {JO_NULL, 0, 0};
#endif
//RBG0
static unsigned char                *rbg0_cell_a = JO_NULL;
static unsigned char                *rbg0_cell_b = JO_NULL;
static unsigned short               *rbg0_map_a = JO_NULL;
static unsigned short               *rbg0_map_a_border = JO_NULL;
static unsigned short               *rbg0_map_b = JO_NULL;
static void                         *rbg0_ktable = JO_NULL;
static void                         *rbg0_rtable = JO_NULL;
/* Over mode of the plane B set with its image (see jo_vdp2_draw_rbg0_plane_b_flat()) */
static unsigned short               rbg0_over_mode_b = 0;
//OTHER
/** @brief The frame buffer is shown (jo_vdp2_start_framebuffer()): the text is not written in the VRAM */
extern bool                         __jo_vdp2_framebuffer_on;
static unsigned int                 screen_flags = 0;
static void                         *back_color = JO_NULL;
/** @brief The back screen color (see jo_vdp2_restore()) */
static jo_color                     back_color_value = JO_COLOR_Black;

/*
██████╗ ███████╗ ██████╗ ██╗███████╗████████╗███████╗██████╗ ███████╗
██╔══██╗██╔════╝██╔════╝ ██║██╔════╝╚══██╔══╝██╔════╝██╔══██╗██╔════╝
██████╔╝█████╗  ██║  ███╗██║███████╗   ██║   █████╗  ██████╔╝███████╗
██╔══██╗██╔══╝  ██║   ██║██║╚════██║   ██║   ██╔══╝  ██╔══██╗╚════██║
██║  ██║███████╗╚██████╔╝██║███████║   ██║   ███████╗██║  ██║███████║
╚═╝  ╚═╝╚══════╝ ╚═════╝ ╚═╝╚══════╝   ╚═╝   ╚══════╝╚═╝  ╚═╝╚══════╝

Every register write goes to a RAM copy of the VDP2 registers. Modified
registers are copied to the hardware during the next VBLANK, so changes are
applied atomically between two frames.
*/

# define JO_VDP2_REG_COUNT              ((JO_VDP2_LAST_REG - JO_VDP2_REG) / 2 + 1)
# define JO_VDP2_REG_INDEX(REG)         ((((unsigned int)&(REG)) - JO_VDP2_REG) >> 1)
# define JO_VDP2_SET(REG, VALUE)        jo_vdp2_shadow_set(JO_VDP2_REG_INDEX(REG), (VALUE))
# define JO_VDP2_GET(REG)               (__jo_vdp2_shadow[JO_VDP2_REG_INDEX(REG)])
# define JO_VDP2_SET_BITS(REG, MASK, VALUE) jo_vdp2_shadow_set_bits(JO_VDP2_REG_INDEX(REG), (MASK), (VALUE))

/*
** Register fields
*/

/** @brief VRAM offset of an address (VDP2 VRAM is 512 KB) */
# define JO_VDP2_VRAM_OFFSET_MASK           (0x7FFFF)
/** @brief VDP2 VRAM size */
# define JO_VDP2_VRAM_SIZE                  (0x80000)
/** @brief VDP2 color RAM size */
# define JO_VDP2_CRAM_SIZE                  (0x1000)

/** @brief TVMD: display enabled */
# define JO_VDP2_TVMD_DISPLAY               (1 << 15)
/** @brief TVMD: the border uses the back screen color */
# define JO_VDP2_TVMD_BORDER_BACK_COLOR     (1 << 8)
/** @brief TVMD: double density interlace */
# define JO_VDP2_TVMD_DOUBLE_DENSITY        (3 << 6)
/** @brief TVMD: single density interlace */
# define JO_VDP2_TVMD_SINGLE_DENSITY        (2 << 6)
/** @brief TVMD: vertical resolution shift */
# define JO_VDP2_TVMD_VRESO_SHIFT           (4)

/** @brief RAMCTL: color RAM mode 1 (2048 colors, RGB 555) */
# define JO_VDP2_RAMCTL_CRAM_MODE_1         (1 << 12)
/** @brief RAMCTL: VRAM bank A divided in A0 and A1 */
# define JO_VDP2_RAMCTL_SPLIT_BANK_A        (1 << 8)
/** @brief RAMCTL: VRAM bank B divided in B0 and B1 */
# define JO_VDP2_RAMCTL_SPLIT_BANK_B        (1 << 9)
/** @brief RAMCTL: rotation data of a VRAM bank (bank: 0=A0, 1=A1, 2=B0, 3=B1) */
# define JO_VDP2_RAMCTL_ROTATION_DATA(BANK, DATA)  ((DATA) << JO_MULT_BY_2(BANK))
/** @brief RAMCTL rotation data: coefficient table */
# define JO_VDP2_ROTATION_DATA_COEFFICIENT  (1)
/** @brief RAMCTL rotation data: pattern name table */
# define JO_VDP2_ROTATION_DATA_PATTERN_NAME (2)
/** @brief RAMCTL rotation data: character pattern */
# define JO_VDP2_ROTATION_DATA_CHARACTER    (3)
/** @brief RAMCTL rotation data mask of a bank */
# define JO_VDP2_ROTATION_DATA_MASK         (3)

/** @brief BGON / CCCTL / MZCTL / CLOFEN / CLOFSL: NBG0 to NBG3 and RBG0 bits */
# define JO_VDP2_SCROLL_SCREENS_MASK        (0x001f)
/** @brief BGON: displayed screens bits (NBG0 to NBG3, RBG0 and RBG1) */
# define JO_VDP2_BGON_DISPLAY_MASK          (0x003f)
/** @brief BGON: transparent pixel disabled bits shift */
# define JO_VDP2_BGON_TRANSPARENCY_SHIFT    (8)
/** @brief CCCTL / CLOFEN / CLOFSL: scroll screens, back screen and sprites bits */
# define JO_VDP2_ALL_SCREENS_MASK           (0x007f)

/** @brief CHCTLA: NBG0 bits */
# define JO_VDP2_CHCTLA_NBG0_MASK           (0x00ff)
/** @brief CHCTLA: NBG1 bits */
# define JO_VDP2_CHCTLA_NBG1_MASK           (0xff00)
/** @brief CHCTLB: NBG2 bits */
# define JO_VDP2_CHCTLB_NBG2_MASK           (0x000f)
/** @brief CHCTLB: NBG3 bits */
# define JO_VDP2_CHCTLB_NBG3_MASK           (0x00f0)
/** @brief CHCTLB: RBG0 bits */
# define JO_VDP2_CHCTLB_RBG0_MASK           (0xff00)
/** @brief CHCTLB: RBG0 bitmap enabled */
# define JO_VDP2_CHCTLB_RBG0_BITMAP         (1 << 9)
/** @brief Bitmap size (JO_VDP2_SIZE): bitmap enabled and size bits */
# define JO_VDP2_BITMAP_SIZE_MASK           (0x0e)
/** @brief Bitmap size: 1024 pixels width */
# define JO_VDP2_BITMAP_WIDTH_1024          (1 << 3)
/** @brief Bitmap size: 512 lines height */
# define JO_VDP2_BITMAP_HEIGHT_512          (1 << 2)

/** @brief Page size (bytes) with 1 word pattern name data */
# define JO_VDP2_PAGE_SIZE_1WORD            (0x2000)
/** @brief Page size (bytes) with 2 words pattern name data */
# define JO_VDP2_PAGE_SIZE_2WORDS           (0x4000)
/** @brief Character number bits of a 1 word pattern name (12 bits mode) */
# define JO_VDP2_CHARACTER_NUMBER_MASK      (0x0fff)
/** @brief Supplementary character number bits (10 bits mode) */
# define JO_VDP2_SUPPLEMENTARY_CHARACTER_MASK (0x1f)
/** @brief Map register: plane address bits */
# define JO_VDP2_MAP_ADDRESS_MASK           (0x3f)
/** @brief Map offset register (MPOFN, MPOFR): offset bits of a screen */
# define JO_VDP2_MAP_OFFSET_MASK            (0x7)

/** @brief PLSZ: plane size bits of a screen */
# define JO_VDP2_PLANE_SIZE_MASK            (0x3)
/** @brief PLSZ: rotation parameter A over mode shift */
# define JO_VDP2_PLSZ_RA_OVER_SHIFT         (10)
/** @brief PLSZ: rotation parameter B plane size shift */
# define JO_VDP2_PLSZ_RB_PLANE_SIZE_SHIFT   (12)
/** @brief PLSZ: rotation parameter B over mode shift */
# define JO_VDP2_PLSZ_RB_OVER_SHIFT         (14)
/** @brief Over mode bits */
# define JO_VDP2_OVER_MODE_MASK             (0x3)

/** @brief ZMCTL: zoom reduction to 1/2 enabled */
# define JO_VDP2_ZOOM_REDUCTION_HALF        (1)
/** @brief ZMCTL: zoom reduction to 1/4 enabled */
# define JO_VDP2_ZOOM_REDUCTION_QUARTER     (2)
/** @brief ZMCTL: zoom reduction bits of a screen */
# define JO_VDP2_ZOOM_REDUCTION_MASK        (0x3)
/** @brief ZMCTL: NBG1 bits shift */
# define JO_VDP2_ZMCTL_NBG1_SHIFT           (8)
/** @brief Zoom and scroll: integer part bits */
# define JO_VDP2_ZOOM_INTEGER_MASK          (0x7)
/** @brief Scroll: integer part bits */
# define JO_VDP2_SCROLL_INTEGER_MASK        (0x7ff)
/** @brief Zoom and scroll: fractional part bits (8 bits) */
# define JO_VDP2_FRACTION_MASK              (0xff00)

/** @brief Table address (LSTA, RPTA, BKTA...): upper part bits */
# define JO_VDP2_TABLE_ADDRESS_HIGH_MASK    (0x7)
/** @brief Table address (BKTA, LCTA): lower part bits */
# define JO_VDP2_TABLE_ADDRESS_LOW_16BITS_MASK  (0xffff)
/** @brief BKTAU: one back screen color per line */
# define JO_VDP2_BKTAU_LINE_MODE        (1 << 15)
/** @brief Table address (LSTA, RPTA): lower part bits (word aligned on 2 words) */
# define JO_VDP2_TABLE_ADDRESS_LOW_MASK     (0xfffe)

/** @brief Priority registers: priority of the first screen (low byte) */
# define JO_VDP2_PRIORITY_LOW_MASK          (0x0007)
/** @brief Priority registers: priority of the second screen (high byte) */
# define JO_VDP2_PRIORITY_HIGH_MASK         (0x0700)
/** @brief Priority registers: both priorities */
# define JO_VDP2_PRIORITY_BOTH_MASK         (JO_VDP2_PRIORITY_LOW_MASK | JO_VDP2_PRIORITY_HIGH_MASK)
/** @brief Priority registers value
 *  @param HIGH Priority of the second screen (0 to 7)
 *  @param LOW Priority of the first screen (0 to 7)
 */
# define JO_VDP2_PRIORITY_PAIR(HIGH, LOW)   (((HIGH) << 8) | (LOW))

/** @brief Color calculation rate registers: rate of the first screen (low byte) */
# define JO_VDP2_COLOR_RATE_LOW_MASK        (0x001f)
/** @brief Color calculation rate registers: rate of the second screen (high byte) */
# define JO_VDP2_COLOR_RATE_HIGH_MASK       (0x1f00)
/** @brief CCCTL: color calculation mode bits (0 = ratio mode, top image ratio) */
# define JO_VDP2_CCCTL_MODE_MASK            (0x0700)
/** @brief CCCTL: color calculation mode: the colors are added (not a ratio) */
# define JO_VDP2_CCCTL_ADD                  (0x0100)

/** @brief SPCTL: sprite type 3 */
# define JO_VDP2_SPCTL_TYPE_3               (3)
/** @brief SPCTL: sprite type 2 (1 priority bit, 3 color calculation bits: 8 blend ratios, see jo_vdp2_set_sprite_fine_blend()) */
# define JO_VDP2_SPCTL_TYPE_2               (2)
/** @brief SPCTL: sprite type F (8 bits frame buffer of the hi-res modes: 256 colors, priority register 0) */
# define JO_VDP2_SPCTL_TYPE_F               (0xF)
/** @brief SPCTL: sprite type bits */
# define JO_VDP2_SPCTL_TYPE_MASK            (0xF)
/** @brief SPCTL: palette and RGB sprites mixed */
# define JO_VDP2_SPCTL_MIXED_COLOR          (1 << 5)
/** @brief SPCTL: color calculation condition bits */
# define JO_VDP2_SPCTL_COLOR_CALC_MASK      (0x3700)
/** @brief SPCTL: color calculation when the sprite priority is <= 7 (all sprites) */
# define JO_VDP2_SPCTL_COLOR_CALC_ALL       (7 << 8)
/** @brief SPCTL: color calculation when the MSB of the color is 1 (the RGB pixels only) */
# define JO_VDP2_SPCTL_COLOR_CALC_MSB       (3 << 12)

/** @brief SCRCTL: NBG0 line scroll bits (the bit 0, the vertical cell scroll, is set apart) */
# define JO_VDP2_SCRCTL_NBG0_MASK           (0x003e)
/** @brief SCRCTL: NBG0 vertical cell scroll bit (shifted by JO_VDP2_SCRCTL_NBG1_SHIFT for NBG1) */
# define JO_VDP2_SCRCTL_VERTICAL_CELL_SCROLL (0x0001)
/** @brief SCRCTL: NBG1 bits shift */
# define JO_VDP2_SCRCTL_NBG1_SHIFT          (8)

/** @brief MZCTL: mosaic size bits */
# define JO_VDP2_MOSAIC_SIZE_MASK           (0xff00)
/** @brief MZCTL: mosaic size value
 *  @param X Horizontal size (1 to 16)
 *  @param Y Vertical size (1 to 16)
 */
# define JO_VDP2_MOSAIC_SIZE(X, Y)          ((((Y) - 1) << 12) | (((X) - 1) << 8))

/** @brief Color offset: value bits (signed 9 bits) */
# define JO_VDP2_COLOR_OFFSET_MASK          (0x1ff)

/** @brief Window end position (whole screen, hardware default) */
# define JO_VDP2_WINDOW_END_X               (0x27e)
/** @brief Window end position (whole screen, hardware default) */
# define JO_VDP2_WINDOW_END_Y               (0x1be)

static unsigned short               __jo_vdp2_shadow[JO_VDP2_REG_COUNT];
static volatile unsigned int        __jo_vdp2_dirty[(JO_VDP2_REG_COUNT + 31) / 32];
static unsigned short               __jo_vdp2_tvmd;
/** @brief The border (outside the display area) takes the back screen color instead of black */
static bool                         __jo_vdp2_border_back_color = false;

/*
** The VDP2 with the image of the VDP1 (see __jo_vdp2_end_frame()): the VDP2 applies a register at the VBLANK after it
** is set, the VDP1 displays the image of a frame later (the table of the frame is sorted and copied, then given to the
** VDP1 at a VBLANK, drawn and displayed in the field after): a VDP2 plane or scroll moved by a frame was displayed 1 to 2
** frames before the sprites and polygons of the same frame (a band of sky under the polygons of the horizon when the
** camera turns, the sprites ahead of a scrolling background), and two frames ending in the same field (1.2 and 0.5
** fields) showed the VDP2 of only one of them (the VDP2 at 30 frames per second, the VDP1 at 60). The scroll registers,
** the color offsets (the flashes and the fades of the sprites with their image), the screens displayed with their VRAM
** cycle patterns (a screen hidden or shown with the sprites of its frame), the windows (with a line window table per
** frame) and the rotation parameters set by the frame callbacks of jo_core_run(), and the colors of
** jo_palette_set_colors(), are kept with the number of the frame and applied at the VBLANK where the VDP1 displays its
** image, as the glows do. The other registers (modes, priorities, ...) and the changes made before jo_core_run() or in
** a VBLANK callback: at the next VBLANK, as before. A register the VDP2 must stop using before a table is freed:
** written at once (see jo_vdp2_now_begin()).
*/
/** @brief Bits of the frame state (see jo_vdp2_frame_register()): one per register up to the color offsets, then groups
 *  of registers applied together: the line scroll tables (LSTA0U to LSTA1L), the back screen (BKTAU, BKTAL), the screens displayed (BGON), the zoom reductions, the line scroll modes and the vertical
 *  cell scroll table (ZMCTL to VCSTAL), the VRAM banks and their cycle patterns (RAMCTL, CYCA0L to CYCB1U: computed with the screens displayed and
 *  their zoom), the windows (WPSX0 to LWTA1L) and the zoom of NBG0 and NBG1 */
# define JO_VDP2_FRAME_FIRST_GROUP          (24)
# define JO_VDP2_FRAME_LINE_SCROLL          (24)
# define JO_VDP2_FRAME_BACK                 (25)
# define JO_VDP2_FRAME_BGON                 (26)
# define JO_VDP2_FRAME_CONTROL              (27)
# define JO_VDP2_FRAME_CYCLES               (28)
# define JO_VDP2_FRAME_WINDOWS              (29)
# define JO_VDP2_FRAME_ZOOM_NBG0            (30)
# define JO_VDP2_FRAME_ZOOM_NBG1            (31)
# define JO_VDP2_FRAME_GROUPS               (8)
# define JO_VDP2_FRAME_LINE_SCROLL_REGISTERS (4)
# define JO_VDP2_FRAME_BACK_REGISTERS       (2)
# define JO_VDP2_FRAME_CONTROL_REGISTERS    (4)
# define JO_VDP2_FRAME_CYCLE_REGISTERS      (9)
# define JO_VDP2_FRAME_WINDOW_REGISTERS     (16)
# define JO_VDP2_FRAME_ZOOM_REGISTERS       (4)
/** @brief Registers applied with the image of their frame (the values kept for each frame) */
# define JO_VDP2_FRAME_BGON_SLOT            (JO_VDP2_FRAME_FIRST_GROUP + JO_VDP2_FRAME_LINE_SCROLL_REGISTERS + JO_VDP2_FRAME_BACK_REGISTERS)
# define JO_VDP2_FRAME_REGISTERS            (JO_VDP2_FRAME_BGON_SLOT + 1 + JO_VDP2_FRAME_CONTROL_REGISTERS + \
                                             JO_VDP2_FRAME_CYCLE_REGISTERS + JO_VDP2_FRAME_WINDOW_REGISTERS + \
                                             2 * JO_VDP2_FRAME_ZOOM_REGISTERS)
/** @brief The register count of each group, where its values are kept in a frame state */
static const unsigned char          __jo_vdp2_frame_group_count[JO_VDP2_FRAME_GROUPS] =
{
    JO_VDP2_FRAME_LINE_SCROLL_REGISTERS, JO_VDP2_FRAME_BACK_REGISTERS, 1, JO_VDP2_FRAME_CONTROL_REGISTERS, JO_VDP2_FRAME_CYCLE_REGISTERS, JO_VDP2_FRAME_WINDOW_REGISTERS,
    JO_VDP2_FRAME_ZOOM_REGISTERS, JO_VDP2_FRAME_ZOOM_REGISTERS
};
static const unsigned char          __jo_vdp2_frame_group_slot[JO_VDP2_FRAME_GROUPS] =
{
    JO_VDP2_FRAME_FIRST_GROUP,
    JO_VDP2_FRAME_FIRST_GROUP + JO_VDP2_FRAME_LINE_SCROLL_REGISTERS,
    JO_VDP2_FRAME_BGON_SLOT,
    JO_VDP2_FRAME_BGON_SLOT + 1,
    JO_VDP2_FRAME_BGON_SLOT + 1 + JO_VDP2_FRAME_CONTROL_REGISTERS,
    JO_VDP2_FRAME_BGON_SLOT + 1 + JO_VDP2_FRAME_CONTROL_REGISTERS + JO_VDP2_FRAME_CYCLE_REGISTERS,
    JO_VDP2_FRAME_BGON_SLOT + 1 + JO_VDP2_FRAME_CONTROL_REGISTERS + JO_VDP2_FRAME_CYCLE_REGISTERS + JO_VDP2_FRAME_WINDOW_REGISTERS,
    JO_VDP2_FRAME_BGON_SLOT + 1 + JO_VDP2_FRAME_CONTROL_REGISTERS + JO_VDP2_FRAME_CYCLE_REGISTERS + JO_VDP2_FRAME_WINDOW_REGISTERS +
    JO_VDP2_FRAME_ZOOM_REGISTERS
};

/** @brief Registers of the current frame (bits of jo_vdp2_frame_register()) */
static unsigned int                 __jo_vdp2_frame_dirty = 0;
/** @brief The rotation parameters set by the current frame */
static bool                         __jo_vdp2_frame_rparams = false;
/** @brief The registers are applied at the next VBLANK even in a frame (see jo_fade_screens(): it waits for the VBLANK) */
static bool                         __jo_vdp2_at_next_vblank = false;
/** @brief The registers are written at once (see jo_vdp2_now_begin()), the bits of the frame state they belong to */
static bool                         __jo_vdp2_now = false;
static unsigned int                 __jo_vdp2_now_bits = 0;

/** @brief Colors of the color RAM applied with the image of their frame (see jo_palette_set_colors()): a ring, allocated
 *  at the first use */
# define JO_VDP2_FRAME_COLORS               (1024)
typedef struct
{
    unsigned short                  index;          // Color in the color RAM
    jo_color                        color;
}                                   jo_vdp2_frame_color;
static jo_vdp2_frame_color          *__jo_vdp2_frame_colors = JO_NULL;
/** @brief The next color written (the main program), the next one applied (the VBLANK): counters, the ring wraps */
static unsigned int                 __jo_vdp2_colors_head = 0;
static unsigned int                 __jo_vdp2_colors_tail = 0;
/** @brief Colors written by the current frame */
static bool                         __jo_vdp2_frame_cram = false;
/** @brief The table of jo_vdp2_set_all_colors() for the frame */
static const jo_color               *__jo_vdp2_frame_all_colors = JO_NULL;

/** @brief The text of jo_printf() (the map of NBG0) written with the image of its frame (see __jo_vdp2_print()): the next
 *  cell written in the ring (a counter, the ring wraps), text written by the current frame */
static unsigned int                 __jo_vdp2_cells_head = 0;
static bool                         __jo_vdp2_frame_text = false;
#ifdef JO_COMPILE_WITH_PRINTF_SUPPORT
/** @brief The ring of the cells of the text, allocated at the first use. A cell: its offset in the map and its value; a
 *  run of a cell (jo_clear_screen_line()): its first offset with JO_VDP2_FRAME_CELL_RUN and its value, then a cell with
 *  its count */
# define JO_VDP2_FRAME_CELLS                (2048)
# define JO_VDP2_FRAME_CELL_RUN             (0x8000)
typedef union
{
    struct
    {
        unsigned short              offset;         // Cell in the map
        unsigned short              value;          // Pattern name
    };
    // One SH-2 word, with the offset in the high half (big endian).
    unsigned int                    packed;
}                                   jo_vdp2_frame_cell;
static jo_vdp2_frame_cell           *__jo_vdp2_frame_cells = JO_NULL;
/** @brief The next cell applied (the VBLANK) */
static unsigned int                 __jo_vdp2_cells_tail = 0;
static void                         jo_vdp2_apply_text(const unsigned int end);
#endif

/** @brief The registers applied with the image of their frame: the scroll of NBG0 to NBG3, the addresses of the line
 *  scroll tables of NBG0 and NBG1 (a table per frame, see jo_vdp2_next_nbg1_line_scroll_xy()), the table of the back screen, the registers of the
 *  rotation parameter B set with its matrix (coefficient table, character over the planes), the color offsets (see
 *  jo_set_screen_color_filter_a()), the screens displayed (BGON) with the VRAM banks and cycle patterns, the zoom of
 *  NBG0 and NBG1 with its reductions, the line scroll modes, and the windows (a line window table per frame, see
 *  jo_vdp2_set_window_lines())
 *  @param index Register index (JO_VDP2_REG_INDEX())
 *  @return Bit of the register in the state of a frame, -1: applied at the next VBLANK
 */
static  __jo_force_inline int       jo_vdp2_frame_register(const unsigned int index)
{
    // SCXIN0, SCXDN0, SCYIN0, SCYDN0
    if (index - JO_VDP2_REG_INDEX(JO_VDP2_SCXIN0) < 4)
        return ((int)(index - JO_VDP2_REG_INDEX(JO_VDP2_SCXIN0)));
    if (index - JO_VDP2_REG_INDEX(JO_VDP2_SCXIN1) < 4)
        return ((int)(index - JO_VDP2_REG_INDEX(JO_VDP2_SCXIN1)) + 4);
    // SCXN2, SCYN2, SCXN3, SCYN3
    if (index - JO_VDP2_REG_INDEX(JO_VDP2_SCXN2) < 4)
        return ((int)(index - JO_VDP2_REG_INDEX(JO_VDP2_SCXN2)) + 8);
    if (index == JO_VDP2_REG_INDEX(JO_VDP2_KTCTL))
        return (12);
    if (index == JO_VDP2_REG_INDEX(JO_VDP2_OVPNRB))
        return (13);
    // LSTA0U, LSTA0L, LSTA1U, LSTA1L
    if (index - JO_VDP2_REG_INDEX(JO_VDP2_LSTA0U) < JO_VDP2_FRAME_LINE_SCROLL_REGISTERS)
        return (JO_VDP2_FRAME_LINE_SCROLL);
    // BKTAU, BKTAL
    if (index - JO_VDP2_REG_INDEX(JO_VDP2_BKTAU) < JO_VDP2_FRAME_BACK_REGISTERS)
        return (JO_VDP2_FRAME_BACK);
    // CLOFEN, CLOFSL, COAR, COAG, COAB, COBR, COBG, COBB
    if (index - JO_VDP2_REG_INDEX(JO_VDP2_CLOFEN) < 8)
        return ((int)(index - JO_VDP2_REG_INDEX(JO_VDP2_CLOFEN)) + 14);
    if (index == JO_VDP2_REG_INDEX(JO_VDP2_BGON))
        return (JO_VDP2_FRAME_BGON);
    // ZMCTL, SCRCTL, VCSTAU, VCSTAL
    if (index - JO_VDP2_REG_INDEX(JO_VDP2_ZMCTL) < JO_VDP2_FRAME_CONTROL_REGISTERS)
        return (JO_VDP2_FRAME_CONTROL);
    // RAMCTL, CYCA0L to CYCB1U
    if (index - JO_VDP2_REG_INDEX(JO_VDP2_RAMCTL) < JO_VDP2_FRAME_CYCLE_REGISTERS)
        return (JO_VDP2_FRAME_CYCLES);
    // WPSX0 to LWTA1L
    if (index - JO_VDP2_REG_INDEX(JO_VDP2_WPSX0) < JO_VDP2_FRAME_WINDOW_REGISTERS)
        return (JO_VDP2_FRAME_WINDOWS);
    // ZMXIN0, ZMXDN0, ZMYIN0, ZMYDN0
    if (index - JO_VDP2_REG_INDEX(JO_VDP2_ZMXIN0) < JO_VDP2_FRAME_ZOOM_REGISTERS)
        return (JO_VDP2_FRAME_ZOOM_NBG0);
    if (index - JO_VDP2_REG_INDEX(JO_VDP2_ZMXIN1) < JO_VDP2_FRAME_ZOOM_REGISTERS)
        return (JO_VDP2_FRAME_ZOOM_NBG1);
    return (-1);
}

/** @brief First register of a bit of jo_vdp2_frame_register()
 *  @param n Bit (0 to 31)
 *  @return Register index (JO_VDP2_REG_INDEX())
 */
static  __jo_force_inline unsigned int  jo_vdp2_frame_register_index(const int n)
{
    static const unsigned char registers[32] =
    {
        JO_VDP2_REG_INDEX(JO_VDP2_SCXIN0), JO_VDP2_REG_INDEX(JO_VDP2_SCXDN0), JO_VDP2_REG_INDEX(JO_VDP2_SCYIN0),
        JO_VDP2_REG_INDEX(JO_VDP2_SCYDN0), JO_VDP2_REG_INDEX(JO_VDP2_SCXIN1), JO_VDP2_REG_INDEX(JO_VDP2_SCXDN1),
        JO_VDP2_REG_INDEX(JO_VDP2_SCYIN1), JO_VDP2_REG_INDEX(JO_VDP2_SCYDN1), JO_VDP2_REG_INDEX(JO_VDP2_SCXN2),
        JO_VDP2_REG_INDEX(JO_VDP2_SCYN2), JO_VDP2_REG_INDEX(JO_VDP2_SCXN3), JO_VDP2_REG_INDEX(JO_VDP2_SCYN3),
        JO_VDP2_REG_INDEX(JO_VDP2_KTCTL), JO_VDP2_REG_INDEX(JO_VDP2_OVPNRB),
        JO_VDP2_REG_INDEX(JO_VDP2_CLOFEN), JO_VDP2_REG_INDEX(JO_VDP2_CLOFSL), JO_VDP2_REG_INDEX(JO_VDP2_COAR),
        JO_VDP2_REG_INDEX(JO_VDP2_COAG), JO_VDP2_REG_INDEX(JO_VDP2_COAB), JO_VDP2_REG_INDEX(JO_VDP2_COBR),
        JO_VDP2_REG_INDEX(JO_VDP2_COBG), JO_VDP2_REG_INDEX(JO_VDP2_COBB),
        0, 0, // (free)
        JO_VDP2_REG_INDEX(JO_VDP2_LSTA0U), JO_VDP2_REG_INDEX(JO_VDP2_BKTAU), JO_VDP2_REG_INDEX(JO_VDP2_BGON),
        JO_VDP2_REG_INDEX(JO_VDP2_ZMCTL), JO_VDP2_REG_INDEX(JO_VDP2_RAMCTL), JO_VDP2_REG_INDEX(JO_VDP2_WPSX0),
        JO_VDP2_REG_INDEX(JO_VDP2_ZMXIN0), JO_VDP2_REG_INDEX(JO_VDP2_ZMXIN1),
    };

    return (registers[n]);
}

/** @brief Registers of a bit of jo_vdp2_frame_register() (from jo_vdp2_frame_register_index())
 *  @param n Bit (0 to 31)
 *  @return Register count
 */
static  __jo_force_inline int       jo_vdp2_frame_register_count(const int n)
{
    return (n < JO_VDP2_FRAME_FIRST_GROUP ? 1 : __jo_vdp2_frame_group_count[n - JO_VDP2_FRAME_FIRST_GROUP]);
}

/** @brief Where the registers of a bit of jo_vdp2_frame_register() are kept in a frame state
 *  @param n Bit (0 to 31)
 *  @return First value (index in jo_vdp2_frame_state.registers)
 */
static  __jo_force_inline int       jo_vdp2_frame_register_slot(const int n)
{
    return (n < JO_VDP2_FRAME_FIRST_GROUP ? n : __jo_vdp2_frame_group_slot[n - JO_VDP2_FRAME_FIRST_GROUP]);
}

/** @brief A change made by the frame callbacks of jo_core_run(): applied with the image of the frame
 *  @param sr Status register of the caller (before its interrupts were masked)
 *  @return true in a frame of jo_core_run(), out of the interrupt handlers (the VBLANK callbacks: at the next VBLANK)
 */
static  __jo_force_inline bool      jo_vdp2_in_frame(const unsigned int sr)
{
    return (__jo_core_frame_open && (sr & JO_SH2_SR_INTERRUPT_MASK) == 0);
}

/** @brief Mark a register changed: applied at the next VBLANK, or with the image of the frame
 *  @param index Register index (JO_VDP2_REG_INDEX())
 *  @param sr Status register of the caller (before its interrupts were masked)
 */
static  __jo_force_inline void      jo_vdp2_shadow_mark(const unsigned int index, const unsigned int sr)
{
    int                             n;

    n = jo_vdp2_frame_register(index);
    if (n >= 0 && __jo_vdp2_now)
        __jo_vdp2_now_bits |= __jo_bits[n];
    if (n >= 0 && !__jo_vdp2_now && !__jo_vdp2_at_next_vblank && jo_vdp2_in_frame(sr))
    {
        __jo_vdp2_frame_dirty |= __jo_bits[n];
        // (a value set before the frame and not applied yet: replaced by the one of the frame)
        __jo_vdp2_dirty[index >> 5] &= ~__jo_bits[index & 31];
    }
    else
        __jo_vdp2_dirty[index >> 5] |= __jo_bits[index & 31];
}

/** @brief Mark all the registers changed (the bits after the last register stay clear: jo_vdp2_commit() wrote after the
 *  registers, values read after the end of __jo_vdp2_shadow) */
static  __jo_force_inline void      jo_vdp2_mark_all_dirty(void)
{
    register unsigned int           i;

    for (JO_ZERO(i); i + 1 < (sizeof(__jo_vdp2_dirty) / sizeof(*__jo_vdp2_dirty)); ++i)
        __jo_vdp2_dirty[i] = ~0u;
    __jo_vdp2_dirty[i] = (JO_VDP2_REG_COUNT % 32) == 0 ? ~0u : (1u << (JO_VDP2_REG_COUNT % 32)) - 1u;
}

/** @brief Set a VDP2 register (applied during the next VBLANK, or with the image of the frame: see
 *  jo_vdp2_frame_register())
 *  @param index Register index (JO_VDP2_REG_INDEX())
 *  @param value Register value
 */
static void                         jo_vdp2_shadow_set(const unsigned int index, const unsigned short value)
{
    unsigned int                    sr;

    sr = __jo_core_disable_interrupts();
    __jo_vdp2_shadow[index] = value;
    jo_vdp2_shadow_mark(index, sr);
    __jo_core_restore_interrupts(sr);
}

/** @brief Set some bits of a VDP2 register (applied during the next VBLANK, or with the image of the frame)
 *  @param index Register index (JO_VDP2_REG_INDEX())
 *  @param mask Bits to change
 *  @param value New value of the bits
 */
static void                         jo_vdp2_shadow_set_bits(const unsigned int index, const unsigned short mask, const unsigned short value)
{
    unsigned int                    sr;

    // (the read and the write with the interrupts masked: a VBLANK callback changing the same register in between)
    sr = __jo_core_disable_interrupts();
    __jo_vdp2_shadow[index] = (__jo_vdp2_shadow[index] & ~mask) | (value & mask);
    jo_vdp2_shadow_mark(index, sr);
    __jo_core_restore_interrupts(sr);
}

/** @brief Copy the modified registers to the VDP2
 *  @remarks Called during VBLANK-IN
 */
static void                         jo_vdp2_commit(void)
{
    register unsigned int           w;
    register unsigned int           bits;
    register unsigned int           index;
    const unsigned short            *src;
    volatile unsigned short         *dst;
    unsigned int                    value;

    for (JO_ZERO(w); w < (sizeof(__jo_vdp2_dirty) / sizeof(*__jo_vdp2_dirty)); ++w)
    {
        bits = __jo_vdp2_dirty[w];
        if (!bits)
            continue;
        JO_ZERO(__jo_vdp2_dirty[w]);
        index = JO_MULT_BY_32(w);
        while ((bits & 0xFF) == 0)
        {
            bits >>= 8;
            index += 8;
        }
        src = __jo_vdp2_shadow + index;
        dst = (volatile unsigned short *)JO_VDP2_REG + index;
        // SHLR puts the current dirty bit in T and advances the mask in one instruction.
#ifdef JO_PC
        (void)value;
        for (; bits; bits >>= 1, ++src, ++dst)
            if (bits & 1)
                *dst = *src;
#else
        __asm__ volatile ("1: shlr %[bits]\n"
                          "bf 2f\n"
                          "mov.w @%[src], %[value]\n"
                          "mov.w %[value], @%[dst]\n"
                          "2: add #2, %[src]\n"
                          "tst %[bits], %[bits]\n"
                          "bf/s 1b\n"
                          "add #2, %[dst]"
                          : [bits] "+&r" (bits), [src] "+&r" (src), [dst] "+&r" (dst), [value] "=&r" (value)
                          :
                          : "t", "memory");
#endif
    }
}

/** @brief Copy the modified registers to the VDP2 immediately */
static void                         jo_vdp2_flush_now(void)
{
    unsigned int                    sr;

    sr = __jo_core_disable_interrupts();
    jo_vdp2_commit();
    __jo_core_restore_interrupts(sr);
}

/*
███████╗ ██████╗██████╗  ██████╗ ██╗     ██╗         ███████╗ ██████╗██████╗ ███████╗███████╗███╗   ██╗███████╗
██╔════╝██╔════╝██╔══██╗██╔═══██╗██║     ██║         ██╔════╝██╔════╝██╔══██╗██╔════╝██╔════╝████╗  ██║██╔════╝
███████╗██║     ██████╔╝██║   ██║██║     ██║         ███████╗██║     ██████╔╝█████╗  █████╗  ██╔██╗ ██║███████╗
╚════██║██║     ██╔══██╗██║   ██║██║     ██║         ╚════██║██║     ██╔══██╗██╔══╝  ██╔══╝  ██║╚██╗██║╚════██║
███████║╚██████╗██║  ██║╚██████╔╝███████╗███████╗    ███████║╚██████╗██║  ██║███████╗███████╗██║ ╚████║███████║
╚══════╝ ╚═════╝╚═╝  ╚═╝ ╚═════╝ ╚══════╝╚══════╝    ╚══════╝ ╚═════╝╚═╝  ╚═╝╚══════╝╚══════╝╚═╝  ╚═══╝╚══════╝
     CONFIGURATION (used to compute map addresses and VRAM cycle patterns)
*/

# define JO_VDP2_SCREEN_NBG0            (0)
# define JO_VDP2_SCREEN_NBG1            (1)
# define JO_VDP2_SCREEN_NBG2            (2)
# define JO_VDP2_SCREEN_NBG3            (3)
# define JO_VDP2_SCREEN_RBG0            (4)
# define JO_VDP2_SCREEN_COUNT           (5)

/* Character color count */
# define JO_VDP2_COLOR_16               (0)
# define JO_VDP2_COLOR_256              (1)
# define JO_VDP2_COLOR_2048             (2)
# define JO_VDP2_COLOR_32768            (3)
# define JO_VDP2_COLOR_16M              (4)

/* Pattern name data */
# define JO_VDP2_PATTERN_1WORD          (0x8000)
# define JO_VDP2_PATTERN_12BIT          (0x4000)

/* Rotation parameter mode (RPMD) */
# define JO_VDP2_ROTATION_PARAMETER_A   (0)
# define JO_VDP2_ROTATION_COEFFICIENT   (2)

/* Over mode: what is displayed outside of the plane */
# define JO_VDP2_OVER_MODE_REPEAT       (0)
# define JO_VDP2_OVER_MODE_CHARACTER    (1)
# define JO_VDP2_OVER_MODE_TRANSPARENT  (3)

/* Line scroll mode (SCRCTL): horizontal line scroll, 1 line */
# define JO_VDP2_LINE_SCROLL_HORIZONTAL (0x02)
/** @brief SCRCTL: NBG0 vertical line scroll bit (shifted by JO_VDP2_SCRCTL_NBG1_SHIFT for NBG1) */
# define JO_VDP2_LINE_SCROLL_VERTICAL   (0x04)
/** @brief SCRCTL: NBG0 horizontal zoom per line bit */
# define JO_VDP2_LINE_ZOOM              (0x08)

typedef struct
{
    bool                            bitmap;
    unsigned char                   color;          // JO_VDP2_COLOR_xxx
    unsigned char                   char_size;      // 0: 1x1 cell, 1: 2x2 cells
    unsigned char                   plane_size;     // 0: 1x1 page, 1: 2x1 pages, 3: 2x2 pages
    unsigned short                  pattern;        // JO_VDP2_PATTERN_xxx
    unsigned char                   palette;        // Supplementary palette number of the 16 colors characters (x 256 colors)
    unsigned int                    cell;           // Character data VRAM offset
    unsigned int                    more_banks;     // The banks after the one of cell that hold characters too
    unsigned int                    map[4];         // Plane VRAM offsets
    unsigned int                    bitmap_addr;    // Bitmap VRAM offset
    unsigned short                  bitmap_size;    // See JO_VDP2_SIZE
    jo_fixed                           zoom_x;
    jo_fixed                           zoom_y;
    jo_fixed                           line_zoom;      // The largest zoom of its lines (see jo_vdp2_set_line_positions())
}                                   jo_vdp2_screen;

static jo_vdp2_screen               __jo_vdp2_screens[JO_VDP2_SCREEN_COUNT];
/** @brief The displayed screens (BGON; see internal/vdp2_malloc.h) */
unsigned int                        __jo_vdp2_displayed_screens = 0;
/* The NBG1 registers hold the configuration of the NBG1 bitmap (see jo_vdp2_use_nbg1_bitmap()) */
static bool                         __jo_vdp2_nbg1_bitmap_registers = false;
/** @brief The NBG1 bitmap has 256 colors at the resolution of the screen (see jo_vdp2_set_nbg1_8bits_bitmap()) */
static bool                         __jo_vdp2_nbg1_native = false;
/** @brief BMPNA and BMPNB: palette number of a 256 colors bitmap (x 256 colors) */
# define JO_VDP2_BMPN_PALETTE_MASK      (0x0007)
/** @brief Sprite type of the 640 and 704 pixels modes (see jo_vdp2_set_hires_sprite_mode()) */
static unsigned short               __jo_vdp2_hires_sprite_type = 0xF;
/** @brief The sprite type of the 320 and 352 pixels modes (3, or 2: see jo_vdp2_set_sprite_fine_blend()) */
static unsigned short               __jo_vdp2_sprite_type = JO_VDP2_SPCTL_TYPE_3;
static void                         jo_vdp2_use_nbg1_bitmap(void);
static bool                         jo_vdp2_nbg1_bitmap_ready(void);
static void                         jo_vdp2_display_nbg1(void);
static unsigned int                 __jo_vdp2_rotation_map[2];
/** @brief Map of the 15 planes around the plane A of the rotation parameter A (see jo_vdp2_set_rbg0_plane_a_8bits_island()),
 *  0: the 16 planes show the map of the image */
static unsigned int                 __jo_vdp2_rotation_island_map = 0;
/** @brief Pages of the maps of RBG0, one under the other: 1 (the same one everywhere) or 4 (see jo_vdp2_enable_rotation_screen()) */
static int                          __jo_vdp2_rotation_pages = 1;

/** @brief Get the VRAM offset of an address
 *  @param addr Address in VDP2 VRAM
 *  @return Offset from the beginning of the VRAM
 */
static  __jo_force_inline unsigned int  jo_vdp2_vram_offset(const void *addr)
{
    return (((unsigned int)addr) & JO_VDP2_VRAM_OFFSET_MASK);
}

/** @brief The NBG1 bitmap displayed (see jo_vdp2_enable_nbg1_double_buffer())
 *  @return The bitmap drawn without double buffer
 */
static  __jo_force_inline jo_color  *jo_vdp2_nbg1_shown_bitmap(void)
{
    return (nbg1_pages[1] != JO_NULL ? nbg1_pages[nbg1_shown_page] : __jo_vdp2_nbg1_bitmap);
}

/** @brief Get the reciprocal of the map page size, scaled by 65536
 *  @param s Screen configuration
 *  @return Multiplier for converting a VRAM byte offset to a page number
 */
static  __jo_force_inline unsigned int jo_vdp2_page_scale(const jo_vdp2_screen *s)
{
    unsigned int                    scale;

    scale = (s->pattern & JO_VDP2_PATTERN_1WORD) ? 65536u / JO_VDP2_PAGE_SIZE_1WORD : 65536u / JO_VDP2_PAGE_SIZE_2WORDS;
    if (s->char_size)
        scale <<= 2;
    return (scale);
}

/** @brief Convert a VRAM byte offset to a page number without division. Every page is a multiple of 256 bytes. */
static  __jo_force_inline unsigned int jo_vdp2_page_number(const unsigned int offset, const unsigned int scale)
{
    return (((offset >> 8) * scale) >> 8);
}

/** @brief Get the supplementary character number bits of a screen
 *  @param s Screen configuration
 *  @return Bits for the pattern name control register
 *  @remarks Gives the upper bits of the character number from the cell address
 */
static unsigned short               jo_vdp2_supplementary_character(const jo_vdp2_screen *s)
{
    unsigned int                    character;

    character = s->cell >> 5;
    if (s->pattern & JO_VDP2_PATTERN_12BIT)
        return (((character >> 12) & 0x7) << 2);
    return ((character >> 10) & JO_VDP2_SUPPLEMENTARY_CHARACTER_MASK);
}

/** @brief Screens whose special function codes change the priority (see jo_vdp2_enable_special_priority()) */
static unsigned short               __jo_vdp2_special_priority_screens = 0;
/** @brief Screens whose special function codes enable the color calculation (see jo_vdp2_enable_special_blend()) */
static unsigned short               __jo_vdp2_special_blend_screens = 0;
/** @brief PNCN: special priority bit of the characters (1 word pattern names) */
# define JO_VDP2_PNCN_SPECIAL_PRIORITY      (1 << 9)
/** @brief PNCN: special color calculation bit of the characters (1 word pattern names) */
# define JO_VDP2_PNCN_SPECIAL_BLEND         (1 << 8)
/** @brief PNCN: supplementary palette number (the upper 3 bits of the palette of the 16 colors characters) */
# define JO_VDP2_PNCN_PALETTE_SHIFT         (5)

/** @brief Update the pattern name control register of a screen
 *  @param n Screen (JO_VDP2_SCREEN_xxx)
 */
static void                         jo_vdp2_update_pattern_register(const int n)
{
    jo_vdp2_screen                  *s;
    static const unsigned int       regs[JO_VDP2_SCREEN_COUNT] =
    {
        JO_VDP2_REG_INDEX(JO_VDP2_PNCN0), JO_VDP2_REG_INDEX(JO_VDP2_PNCN1), JO_VDP2_REG_INDEX(JO_VDP2_PNCN2),
        JO_VDP2_REG_INDEX(JO_VDP2_PNCN3), JO_VDP2_REG_INDEX(JO_VDP2_PNCR)
    };

    s = &__jo_vdp2_screens[n];
    jo_vdp2_shadow_set(regs[n], (s->pattern & (JO_VDP2_PATTERN_1WORD | JO_VDP2_PATTERN_12BIT)) | jo_vdp2_supplementary_character(s) |
                                (s->palette << JO_VDP2_PNCN_PALETTE_SHIFT) |
                                ((__jo_vdp2_special_priority_screens & __jo_bits[n]) ? JO_VDP2_PNCN_SPECIAL_PRIORITY : 0) |
                                ((__jo_vdp2_special_blend_screens & __jo_bits[n]) ? JO_VDP2_PNCN_SPECIAL_BLEND : 0));
}

/** @brief Update the map registers of a normal scroll screen
 *  @param n Screen (JO_VDP2_SCREEN_NBG0 to JO_VDP2_SCREEN_NBG3)
 *  @remarks Does nothing for RBG0 (see jo_vdp2_update_rotation_map_registers())
 */
static void                         jo_vdp2_update_map_registers(const int n)
{
    jo_vdp2_screen                  *s;
    unsigned int                    p[4];
    register unsigned int           i;
    unsigned int                    offset;
    unsigned int                    index;
    unsigned int                    scale;

    if (n >= JO_VDP2_SCREEN_RBG0)
        return;
    if (n == JO_VDP2_SCREEN_NBG1)
        __jo_vdp2_nbg1_bitmap_registers = false;
    s = &__jo_vdp2_screens[n];
    scale = jo_vdp2_page_scale(s);
    for (JO_ZERO(i); i < 4; ++i)
        p[i] = jo_vdp2_page_number(s->map[i], scale);
    offset = (p[0] >> 6) & 7;
    // MPABNx and MPCDNx registers are consecutive for each screen
    index = JO_VDP2_REG_INDEX(JO_VDP2_MPABN0) + JO_MULT_BY_2(n);
    jo_vdp2_shadow_set(index, ((p[1] & JO_VDP2_MAP_ADDRESS_MASK) << 8) | (p[0] & JO_VDP2_MAP_ADDRESS_MASK));
    jo_vdp2_shadow_set(index + 1, ((p[3] & JO_VDP2_MAP_ADDRESS_MASK) << 8) | (p[2] & JO_VDP2_MAP_ADDRESS_MASK));
    JO_VDP2_SET_BITS(JO_VDP2_MPOFN, JO_VDP2_MAP_OFFSET_MASK * __jo_bits[JO_MULT_BY_4(n)], offset * __jo_bits[JO_MULT_BY_4(n)]);
}

/** @brief Update the map registers of the rotation parameters A and B */
static void                         jo_vdp2_update_rotation_map_registers(void)
{
    register unsigned int           i;
    unsigned int                    scale;
    unsigned int                    pa;
    unsigned int                    pb;
    unsigned int                    border;
    unsigned int                    offset_a;
    unsigned int                    offset_b;
    unsigned int                    row;
    unsigned int                    next;

    scale = jo_vdp2_page_scale(&__jo_vdp2_screens[JO_VDP2_SCREEN_RBG0]);
    offset_a = jo_vdp2_page_number(__jo_vdp2_rotation_map[0], scale);
    offset_b = jo_vdp2_page_number(__jo_vdp2_rotation_map[1], scale);
    pa = offset_a & JO_VDP2_MAP_ADDRESS_MASK;
    pb = offset_b & JO_VDP2_MAP_ADDRESS_MASK;
    border = __jo_vdp2_rotation_island_map ? jo_vdp2_page_number(__jo_vdp2_rotation_island_map, scale) & JO_VDP2_MAP_ADDRESS_MASK : pa;
    // 16 planes for each rotation parameter (MPABRA to MPOPRA, MPABRB to MPOPRB)
    for (JO_ZERO(i); i < 8; ++i)
    {
        // (4 planes per row: 2 registers of 2 planes)
        row = __jo_vdp2_rotation_pages == 16 ? i * 2 : __jo_vdp2_rotation_pages > 1 ? i >> 1 : 0;
        next = __jo_vdp2_rotation_pages == 16 ? row + 1 : row;
        jo_vdp2_shadow_set(JO_VDP2_REG_INDEX(JO_VDP2_MPABRA) + i, ((border + next) << 8) | ((i ? border : pa) + row));
        jo_vdp2_shadow_set(JO_VDP2_REG_INDEX(JO_VDP2_MPABRB) + i, ((pb + next) << 8) | (pb + row));
    }
    JO_VDP2_SET_BITS(JO_VDP2_MPOFR, JO_VDP2_MAP_OFFSET_MASK, offset_a >> 6);
    JO_VDP2_SET_BITS(JO_VDP2_MPOFR, JO_VDP2_MAP_OFFSET_MASK << 4, (offset_b >> 6) << 4);
}

/** @brief Update the character control registers of a screen
 *  @param n Screen (JO_VDP2_SCREEN_xxx)
 */
static void                         jo_vdp2_update_character_registers(const int n)
{
    jo_vdp2_screen                  *s;
    unsigned short                  a;
    unsigned short                  b;

    s = &__jo_vdp2_screens[n];
    a = JO_VDP2_GET(JO_VDP2_CHCTLA);
    b = JO_VDP2_GET(JO_VDP2_CHCTLB);
    switch (n)
    {
        case JO_VDP2_SCREEN_NBG0:
            a &= ~JO_VDP2_CHCTLA_NBG0_MASK;
            a |= (s->color & 7) << 4;
            if (s->bitmap)
                a |= s->bitmap_size & JO_VDP2_BITMAP_SIZE_MASK;
            else
                a |= s->char_size & 1;
            break;
        case JO_VDP2_SCREEN_NBG1:
            a &= ~JO_VDP2_CHCTLA_NBG1_MASK;
            a |= (s->color & 3) << 12;
            if (s->bitmap)
                a |= (s->bitmap_size & JO_VDP2_BITMAP_SIZE_MASK) << 8;
            else
                a |= (s->char_size & 1) << 8;
            break;
        case JO_VDP2_SCREEN_NBG2:
            b &= ~JO_VDP2_CHCTLB_NBG2_MASK;
            b |= ((s->color & 1) << 1) | (s->char_size & 1);
            break;
        case JO_VDP2_SCREEN_NBG3:
            b &= ~JO_VDP2_CHCTLB_NBG3_MASK;
            b |= ((s->color & 1) << 5) | ((s->char_size & 1) << 4);
            break;
        case JO_VDP2_SCREEN_RBG0:
            b &= ~JO_VDP2_CHCTLB_RBG0_MASK;
            b |= (s->color & 7) << 12;
            if (s->bitmap)
                b |= ((s->bitmap_size & JO_VDP2_BITMAP_HEIGHT_512) << 8) | JO_VDP2_CHCTLB_RBG0_BITMAP;
            else
                b |= (s->char_size & 1) << 8;
            break;
    }
    JO_VDP2_SET(JO_VDP2_CHCTLA, a);
    JO_VDP2_SET(JO_VDP2_CHCTLB, b);
}

/*
** VRAM cycle patterns
**
** Each VRAM bank gives 8 access slots per pixel group (T0 to T7). Every enabled
** normal scroll screen needs pattern name reads (cell mode) and character or
** bitmap reads in the banks where its data lives. Banks used by the rotation
** scroll (RAMCTL.RDBS) are not driven by the cycle pattern registers.
*/
# define JO_VDP2_CYCLE_PATTERN_NAME(N)  (0x0 + (N))
# define JO_VDP2_CYCLE_CHARACTER(N)     (0x4 + (N))
# define JO_VDP2_CYCLE_VERTICAL_CELL_SCROLL(N) (0xC + (N))
# define JO_VDP2_CYCLE_CPU              (0xE)
# define JO_VDP2_CYCLE_NONE             (0xF)
/** @brief Access slots of a bank (T0 to T7) */
# define JO_VDP2_CYCLE_SLOTS            (8)

/** @brief Get the VRAM bank of an offset
 *  @param offset VRAM offset
 *  @return Bank index (0 = A0, 1 = A1, 2 = B0, 3 = B1)
 *  @remarks When a bank is not divided, the first half is returned
 */
static unsigned int                 jo_vdp2_bank_of(const unsigned int offset)
{
    unsigned short                  ramctl;
    unsigned int                    bank;

    ramctl = JO_VDP2_GET(JO_VDP2_RAMCTL);
    bank = (offset >> 17) & 3;
    // Bank index: A0=0, A1=1, B0=2, B1=3. When a bank pair is not split, use the first half
    if (bank < 2 && !(ramctl & JO_VDP2_RAMCTL_SPLIT_BANK_A))
        return (0);
    if (bank >= 2 && !(ramctl & JO_VDP2_RAMCTL_SPLIT_BANK_B))
        return (2);
    return (bank);
}

/** @brief The largest horizontal reduction of a screen: the one of its zoom or of its lines
 *  @param s Screen configuration
 *  @return Texels per pixel read by the VDP2 (over JO_FIXED_1: a reduction)
 */
static  __jo_force_inline jo_fixed  jo_vdp2_reduction(const jo_vdp2_screen *s)
{
    jo_fixed                        zoom;

    zoom = JO_MAX(s->zoom_x, s->line_zoom);
    return (__jo_screen.hires ? JO_DIV_BY_2(zoom) : zoom);
}

/** @brief Get the VRAM accesses needed to read the characters of a screen
 *  @param s Screen configuration
 *  @return Number of access slots (more colors or a reduction need more accesses)
 */
static unsigned int                 jo_vdp2_character_access_count(const jo_vdp2_screen *s)
{
    static const unsigned char      counts[5] = {1, 2, 4, 4, 8};
    unsigned int                    count;
    jo_fixed                        zoom;

    count = counts[s->color > 4 ? 4 : s->color];
    // Reduction needs more accesses
    zoom = jo_vdp2_reduction(s);
    if (zoom > JO_FIXED_2)
        count <<= 2;
    else if (zoom > JO_FIXED_1)
        count <<= 1;
    return (count);
}

/** @brief Get the VRAM accesses needed to read the map of a screen
 *  @param s Screen configuration
 *  @return 1, 2 for a reduction to 1/2, 4 to 1/4 (VDP2 manual, chapter 3.3, table 3.2)
 */
static unsigned int                 jo_vdp2_pattern_name_access_count(const jo_vdp2_screen *s)
{
    jo_fixed                        zoom;

    zoom = jo_vdp2_reduction(s);
    return (zoom > JO_FIXED_2 ? 4 : zoom > JO_FIXED_1 ? 2 : 1);
}

/** @brief Check if a VRAM bank is used by the rotation scroll screen
 *  @param bank Bank index (0 = A0, 1 = A1, 2 = B0, 3 = B1)
 *  @return true if RBG0 is displayed and reads this bank
 */
static bool                         jo_vdp2_is_bank_used_by_rotation(const unsigned int bank)
{
    if (!(__jo_vdp2_displayed_screens & JO_RBG0_SCREEN))
        return (false);
    return ((JO_VDP2_GET(JO_VDP2_RAMCTL) & (3u * __jo_bits[JO_MULT_BY_2(bank)])) != 0);
}

/** @brief RBG0 and RBG1 are displayed together (see jo_vdp2_enable_rotation_pair()) */
static bool                         __jo_vdp2_rotation_pair = false;

/** @brief The banks of RBG0 and RBG1 displayed together. The ones of RBG1 are fixed by the VDP2 (its map in B1) */
# define JO_VDP2_PAIR_PICTURE_BANK      (0)
# define JO_VDP2_PAIR_DEPTHS_BANK       (1)
# define JO_VDP2_PAIR_BACK_CELLS_BANK   (2)
# define JO_VDP2_PAIR_BACK_MAP_BANK     (3)

#ifdef JO_DEBUG

/** @brief Check the banks of the pattern name reads (once): 2 banks at most in a cycle, A0 or B0, and A1 or B1 (VDP2 manual,
 *  chapter 3.3; A or B when a bank is not split). The maps of the scroll screens in A0 and B0 (or A1 and B1): a console
 *  displays the character 0 everywhere, or the same character on the whole line, the emulators display them. The map of
 *  RBG0 counts too (its bank is not in the access slots), and the one of RBG1, always in B1
 *  @param slots The access slots of each bank (see jo_vdp2_update_cycle_patterns())
 */
static void                         jo_vdp2_check_pattern_name_banks(unsigned char slots[4][8])
{
    static bool                     reported = false;
    bool                            names[4];
    unsigned int                    bank;
    unsigned int                    i;

    for (JO_ZERO(bank); bank < 4; ++bank)
    {
        names[bank] = false;
        for (JO_ZERO(i); i < 8; ++i)
            if (slots[bank][i] <= JO_VDP2_CYCLE_PATTERN_NAME(3))
                names[bank] = true;
        if (jo_vdp2_is_bank_used_by_rotation(bank) &&
            ((unsigned int)(JO_VDP2_GET(JO_VDP2_RAMCTL) >> JO_MULT_BY_2(bank)) & JO_VDP2_ROTATION_DATA_MASK) == JO_VDP2_ROTATION_DATA_PATTERN_NAME)
            names[bank] = true;
    }
    if (__jo_vdp2_rotation_pair)
        names[JO_VDP2_PAIR_BACK_MAP_BANK] = true;
    if (!reported && ((names[0] && names[2]) || (names[1] && names[3])))
    {
        reported = true;
        jo_core_error("VDP2 maps in A0 and B0 or in A1 and B1: wrong on a console (see jo_vdp2_malloc())");
    }
}

#endif

/** @brief The halves of the VRAM (bit 0: A0 and A1, bit 1: B0 and B1) with a bank read by the rotation at each dot, for the registers of the next VBLANK,
 *  and until it */
static volatile unsigned int        __jo_vdp2_closed_halves = 0;
static volatile unsigned int        __jo_vdp2_closed_until_vblank = 0;

/** @brief TVSTAT: in the VBLANK. VCNT: its bits, after the synchronization it counts to 512 at the end of the frame */
# define JO_VDP2_TVSTAT_VBLANK              (1 << 3)
# define JO_VDP2_VCNT_MASK                  (0x3FF)
# define JO_VDP2_VCNT_END                   (512)
/** @brief After all the lines: a light gun uses the counters */
# define JO_VDP2_NO_LINE                    (JO_VDP2_VCNT_MASK + 1)
/** @brief The lines of a frame */
# define JO_VDP2_LINES_PAL                  (313)
# define JO_VDP2_LINES_NTSC                 (263)

int                                 __jo_vdp2_frame_lines(void)
{
    return (jo_core_get_refresh_rate() == 50 ? JO_VDP2_LINES_PAL : JO_VDP2_LINES_NTSC);
}

/** @brief The registers of the VDP2 are on the B-bus: never read during a copy of the SCU DMA to it, even by the CPU
 *  that only waits (a console can freeze, no emulator shows it)
 */
int                                 __jo_vdp2_vblank_line(void)
{
#ifdef JO_PC
    // (the picture is made at the VBLANK, at once: the memory is free the rest of the time, and there is time for all)
    return (JO_TV_HEIGHT);
#else
    int                             line = 0;

    __jo_bus_begin();
    if (JO_VDP2_TVSTAT & JO_VDP2_TVSTAT_VBLANK)
        line = JO_VDP2_EXTEN & JO_VDP2_EXTEN_EXLTEN ? JO_VDP2_NO_LINE : JO_VDP2_VCNT & JO_VDP2_VCNT_MASK;
    __jo_bus_end();
    if (line == JO_VDP2_NO_LINE)
        return (JO_TV_HEIGHT);
    return (line > JO_VDP2_LINES_PAL ? line + __jo_vdp2_frame_lines() - JO_VDP2_VCNT_END : line);
#endif
}

bool                                __jo_vdp2_is_vblank_needed(const void * const address)
{
    unsigned int                    half;

    if (((unsigned int)address ^ JO_VDP2_VRAM) & ~(JO_CACHE_THROUGH(0) | JO_VDP2_VRAM_OFFSET_MASK))
        return (false);
    half = jo_vdp2_bank_of(jo_vdp2_vram_offset(address)) / 2;
    return (((JO_SHARED(__jo_vdp2_closed_halves) | JO_SHARED(__jo_vdp2_closed_until_vblank)) & (1u << half)) != 0);
}

/** @brief Keep the CPU accesses that the VDP2 allows (VDP2 manual, chapter 3): in the same slot in the 2 halves of a bank, after a slot
 *  without a read in both halves. In another slot, a console loses a part of the 32 bits writes, the emulators do not
 *  @param slots The access slots of each bank (see jo_vdp2_update_cycle_patterns())
 */
static void                         jo_vdp2_remove_forbidden_cpu_slots(unsigned char slots[4][JO_VDP2_CYCLE_SLOTS])
{
    unsigned char                   *a;
    unsigned char                   *b;
    unsigned int                    half;
    unsigned int                    i;
    bool                            is_free;
    bool                            was_free;

    for (JO_ZERO(half); half < 4; half += 2)
    {
        a = slots[half];
        b = slots[half + 1];
        was_free = a[JO_VDP2_CYCLE_SLOTS - 1] >= JO_VDP2_CYCLE_CPU && b[JO_VDP2_CYCLE_SLOTS - 1] >= JO_VDP2_CYCLE_CPU;
        for (JO_ZERO(i); i < JO_VDP2_CYCLE_SLOTS; ++i)
        {
            is_free = a[i] >= JO_VDP2_CYCLE_CPU && b[i] >= JO_VDP2_CYCLE_CPU;
            if (!is_free || !was_free)
            {
                if (a[i] == JO_VDP2_CYCLE_CPU)
                    a[i] = JO_VDP2_CYCLE_NONE;
                if (b[i] == JO_VDP2_CYCLE_CPU)
                    b[i] = JO_VDP2_CYCLE_NONE;
            }
            was_free = is_free;
        }
    }
}

/** @brief Compute the VRAM cycle patterns of the displayed normal scroll screens
 *  @remarks Must be called after any change of the screens configuration
 */
static void                         jo_vdp2_update_cycle_patterns(void)
{
    static const unsigned char      bitmap_bpp4[5] = {1, 2, 4, 4, 8};
    unsigned char                   slots[4][8];
    unsigned char                   used[4];
    register unsigned int           n;
    register unsigned int           i;
    unsigned int                    count;
    unsigned int                    first;
    unsigned int                    bank;
    unsigned int                    pattern_name_slot;
    unsigned int                    banks_of_bitmap;
    unsigned int                    k;
    jo_vdp2_screen                  *s;

    for (JO_ZERO(n); n < 4; ++n)
    {
        JO_ZERO(used[n]);
        for (JO_ZERO(i); i < 8; ++i)
            slots[n][i] = (i < 4) ? JO_VDP2_CYCLE_NONE : JO_VDP2_CYCLE_CPU;
    }
    // The vertical cell scroll table of NBG0: only in T0 or T1 (the first one of its bank)
    if (nbg0_column_tables != JO_NULL && (__jo_vdp2_displayed_screens & (1 << JO_VDP2_SCREEN_NBG0)))
    {
        bank = jo_vdp2_bank_of(jo_vdp2_vram_offset(nbg0_column_tables));
        slots[bank][used[bank]++] = JO_VDP2_CYCLE_VERTICAL_CELL_SCROLL(JO_VDP2_SCREEN_NBG0);
    }
    for (JO_ZERO(n); n < 4; ++n)
    {
        if (!(__jo_vdp2_displayed_screens & __jo_bits[n]))
            continue;
        s = &__jo_vdp2_screens[n];
        JO_ZERO(pattern_name_slot);
        if (s->bitmap)
        {
            count = jo_vdp2_character_access_count(s);
            if (count > 4)
                count = 4;
            // A bitmap can span several banks
            banks_of_bitmap = (((s->bitmap_size & JO_VDP2_BITMAP_WIDTH_1024) ? 1024 : 512) * ((s->bitmap_size & JO_VDP2_BITMAP_HEIGHT_512) ? 512 : 256) *
                              bitmap_bpp4[s->color > 4 ? 4 : s->color]) / 2;
            banks_of_bitmap = (banks_of_bitmap + JO_VDP2_BANK_SIZE - 1) / JO_VDP2_BANK_SIZE;
            // (the double buffer of NBG1: the banks of its 2 bitmaps, the one displayed changes in a VBLANK without them)
            if (n == JO_VDP2_SCREEN_NBG1 && nbg1_pages[1] != JO_NULL)
                banks_of_bitmap = 4;
            for (JO_ZERO(i); i < banks_of_bitmap; ++i)
            {
                bank = jo_vdp2_bank_of((s->bitmap_addr + (i << 17)) & JO_VDP2_VRAM_OFFSET_MASK);
                if (jo_vdp2_is_bank_used_by_rotation(bank))
                    continue;
                for (first = used[bank]; first < 4 && first < used[bank] + count; ++first)
                    slots[bank][first] = JO_VDP2_CYCLE_CHARACTER(n);
                used[bank] = first;
            }
            continue;
        }
        // Pattern name read
        for (JO_ZERO(i); i < 4; ++i)
        {
            if (!s->map[i] && i)
                continue;
            bank = jo_vdp2_bank_of(s->map[i]);
            if (jo_vdp2_is_bank_used_by_rotation(bank))
                continue;
            if (slots[bank][0] == JO_VDP2_CYCLE_PATTERN_NAME(n) || slots[bank][1] == JO_VDP2_CYCLE_PATTERN_NAME(n) ||
                slots[bank][2] == JO_VDP2_CYCLE_PATTERN_NAME(n) || slots[bank][3] == JO_VDP2_CYCLE_PATTERN_NAME(n))
                continue;
            // (a reduction reads its map 2 or 4 times; in high resolution, without the slots of the CPU for the characters,
            // only once)
            for (count = __jo_screen.hires ? 1 : jo_vdp2_pattern_name_access_count(s); count > 0 && used[bank] < 4; --count)
            {
                pattern_name_slot = used[bank];
                slots[bank][used[bank]++] = JO_VDP2_CYCLE_PATTERN_NAME(n);
            }
        }
        // Character pattern reads (after the pattern name read)
        for (JO_ZERO(k); k <= s->more_banks; ++k)
        {
            bank = jo_vdp2_bank_of(s->cell + k * JO_VDP2_BANK_SIZE);
            if (jo_vdp2_is_bank_used_by_rotation(bank))
                continue;
            count = jo_vdp2_character_access_count(s);
            first = used[bank] > pattern_name_slot ? used[bank] : pattern_name_slot;
            for (JO_ZERO(i); i < count && first < 4; ++i, ++first)
                slots[bank][first] = JO_VDP2_CYCLE_CHARACTER(n);
            if (first > used[bank])
                used[bank] = first;
            // T0 to T3 full (4 screens in one bank, like the 2 glow layers with the map of NBG1): the characters in T4 to T7,
            // taken from the CPU. In normal resolution the character reads of a pattern name read at Tn can be from Tn+4 to
            // T7 (VDP2 manual, chapter 3: T0 -> T4-T7, T1 -> T5-T7, T2 -> T6-T7, T3 -> T7); in high resolution never. Without
            // a slot the screen was not displayed at all (the second glow, NBG3, never seen in a game)
            if (i < count && !__jo_screen.hires)
            {
                for (first = pattern_name_slot + 4; i < count && first < 8; ++first)
                {
                    if (slots[bank][first] != JO_VDP2_CYCLE_CPU)
                        continue;
                    slots[bank][first] = JO_VDP2_CYCLE_CHARACTER(n);
                    ++i;
                }
            }
        }
    }
    // The vertical cell scroll table of NBG1: one read in T0 to T2 of the bank of the table (the effect is enabled only
    // with this slot, in the same VBLANK)
    JO_ZERO(n);
    if (nbg1_vertical_cell_scroll_table != JO_NULL && (__jo_vdp2_displayed_screens & (1 << JO_VDP2_SCREEN_NBG1)))
    {
        bank = jo_vdp2_bank_of(jo_vdp2_vram_offset(nbg1_vertical_cell_scroll_table));
        if (!jo_vdp2_is_bank_used_by_rotation(bank) && used[bank] < 3)
        {
            slots[bank][used[bank]++] = JO_VDP2_CYCLE_VERTICAL_CELL_SCROLL(JO_VDP2_SCREEN_NBG1);
            n = JO_VDP2_SCRCTL_VERTICAL_CELL_SCROLL << JO_VDP2_SCRCTL_NBG1_SHIFT;
        }
    }
    JO_VDP2_SET_BITS(JO_VDP2_SCRCTL, JO_VDP2_SCRCTL_VERTICAL_CELL_SCROLL << JO_VDP2_SCRCTL_NBG1_SHIFT, n);
#ifdef JO_DEBUG
    jo_vdp2_check_pattern_name_banks(slots);
#endif
    JO_ZERO(k);
    for (JO_ZERO(bank); bank < 4; ++bank)
        if (jo_vdp2_is_bank_used_by_rotation(bank))
            k |= __jo_bits[bank / 2];
    JO_SHARED(__jo_vdp2_closed_until_vblank) = JO_SHARED(__jo_vdp2_closed_until_vblank) | JO_SHARED(__jo_vdp2_closed_halves);
    JO_SHARED(__jo_vdp2_closed_halves) = k;
    jo_vdp2_remove_forbidden_cpu_slots(slots);
    for (JO_ZERO(n); n < 4; ++n)
    {
        jo_vdp2_shadow_set(JO_VDP2_REG_INDEX(JO_VDP2_CYCA0L) + JO_MULT_BY_2(n),
                           (slots[n][0] << 12) | (slots[n][1] << 8) | (slots[n][2] << 4) | slots[n][3]);
        jo_vdp2_shadow_set(JO_VDP2_REG_INDEX(JO_VDP2_CYCA0U) + JO_MULT_BY_2(n),
                           (slots[n][4] << 12) | (slots[n][5] << 8) | (slots[n][6] << 4) | slots[n][7]);
    }
}

/** @brief BGON: RBG1 */
# define JO_VDP2_BGON_RBG1                  (1 << 5)

/** @brief Set the displayed screens
 *  @param flags Screens (JO_NBG0_SCREEN, etc)
 */
static void                         jo_vdp2_set_displayed_screens(const unsigned int flags)
{
    // (bit 5 of BGON is RBG1, not the back screen: JO_BACK_SCREEN, (1 << 5) in the flags, turned RBG1 on)
    __jo_vdp2_displayed_screens = flags & JO_VDP2_SCROLL_SCREENS_MASK;
    // (RBG1 and RBG0: no normal screen can be displayed)
    if (__jo_vdp2_rotation_pair)
        __jo_vdp2_displayed_screens &= JO_RBG0_SCREEN;
    JO_VDP2_SET_BITS(JO_VDP2_BGON, JO_VDP2_BGON_DISPLAY_MASK, (unsigned short)(__jo_vdp2_displayed_screens |
                     (__jo_vdp2_rotation_pair && __jo_vdp2_displayed_screens ? JO_VDP2_BGON_RBG1 : 0)));
    jo_vdp2_update_cycle_patterns();
}

/** @brief Set a screen in cell mode
 *  @param n Screen (JO_VDP2_SCREEN_xxx)
 *  @param color Color count (JO_VDP2_COLOR_xxx)
 *  @param char_size Character size (0: 1x1 cell, 1: 2x2 cells)
 */
static void                         jo_vdp2_set_character_mode(const int n, const unsigned char color, const unsigned char char_size)
{
    __jo_vdp2_screens[n].bitmap = false;
    __jo_vdp2_screens[n].color = color;
    __jo_vdp2_screens[n].char_size = char_size;
    jo_vdp2_update_character_registers(n);
    jo_vdp2_update_pattern_register(n);
    if (n < JO_VDP2_SCREEN_RBG0)
        jo_vdp2_update_map_registers(n);
    else
        jo_vdp2_update_rotation_map_registers();
    jo_vdp2_update_cycle_patterns();
}

/** @brief Set the character pattern table of a screen
 *  @param n Screen (JO_VDP2_SCREEN_xxx)
 *  @param cell Address of the characters in VRAM
 *  @param pattern Pattern name data mode (JO_VDP2_PATTERN_xxx)
 */
static void                         jo_vdp2_set_cell(const int n, const void *cell, const unsigned short pattern)
{
    __jo_vdp2_screens[n].cell = jo_vdp2_vram_offset(cell);
    JO_ZERO(__jo_vdp2_screens[n].more_banks);
    __jo_vdp2_screens[n].pattern = pattern;
    jo_vdp2_update_pattern_register(n);
    if (n < JO_VDP2_SCREEN_RBG0)
        jo_vdp2_update_map_registers(n);
    else
        jo_vdp2_update_rotation_map_registers();
    jo_vdp2_update_cycle_patterns();
}

/** @brief Set the plane size of a screen
 *  @param n Screen (JO_VDP2_SCREEN_xxx)
 *  @param size 0: 1x1 page, 1: 2x1 pages, 3: 2x2 pages
 */
static void                         jo_vdp2_set_plane_size(const int n, const unsigned char size)
{
    __jo_vdp2_screens[n].plane_size = size & 3;
    JO_VDP2_SET_BITS(JO_VDP2_PLSZ, JO_VDP2_PLANE_SIZE_MASK * __jo_bits[JO_MULT_BY_2(n)], (size & JO_VDP2_PLANE_SIZE_MASK) * __jo_bits[JO_MULT_BY_2(n)]);
    if (n < JO_VDP2_SCREEN_RBG0)
        jo_vdp2_update_map_registers(n);
    else
        jo_vdp2_update_rotation_map_registers();
}

/** @brief Use the same map for the 4 planes of a normal scroll screen
 *  @param n Screen (JO_VDP2_SCREEN_NBG0 to JO_VDP2_SCREEN_NBG3)
 *  @param map Address of the map in VRAM
 */
static void                         jo_vdp2_set_map(const int n, const void *map)
{
    jo_vdp2_screen                  *s;

    s = &__jo_vdp2_screens[n];
    s->map[0] = jo_vdp2_vram_offset(map);
    s->map[1] = s->map[0];
    s->map[2] = s->map[0];
    s->map[3] = s->map[0];
    jo_vdp2_update_map_registers(n);
    jo_vdp2_update_cycle_patterns();
}

/** @brief Use the same map for the 16 planes of a rotation parameter
 *  @param parameter 0: rotation parameter A, 1: rotation parameter B
 *  @param map Address of the map in VRAM
 */
static void                         jo_vdp2_set_rotation_map(const int parameter, const void *map)
{
    __jo_vdp2_rotation_map[parameter] = jo_vdp2_vram_offset(map);
    jo_vdp2_update_rotation_map_registers();
}

/** @brief Set a screen in bitmap mode
 *  @param n Screen (JO_VDP2_SCREEN_NBG0 or JO_VDP2_SCREEN_NBG1)
 *  @param color Color count (JO_VDP2_COLOR_xxx)
 *  @param size Bitmap size (see JO_VDP2_SIZE)
 *  @param addr Address of the bitmap in VRAM
 */
static void                         jo_vdp2_set_bitmap(const int n, const unsigned char color, const unsigned short size, const void *addr)
{
    jo_vdp2_screen                  *s;

    s = &__jo_vdp2_screens[n];
    s->bitmap = true;
    s->color = color;
    s->bitmap_size = size;
    s->bitmap_addr = jo_vdp2_vram_offset(addr);
    jo_vdp2_update_character_registers(n);
    JO_VDP2_SET_BITS(JO_VDP2_MPOFN, JO_VDP2_MAP_OFFSET_MASK << JO_MULT_BY_4(n), ((s->bitmap_addr / JO_VDP2_BANK_SIZE) & JO_VDP2_MAP_OFFSET_MASK) << JO_MULT_BY_4(n));
    jo_vdp2_update_cycle_patterns();
    if (n == JO_VDP2_SCREEN_NBG1)
        __jo_vdp2_nbg1_bitmap_registers = true;
}

/** @brief Set the back screen color
 *  @param addr Address of the back screen color table in VRAM
 *  @param color Color
 */
static void                         jo_vdp2_set_back_color(void *addr, const jo_color color)
{
    unsigned int                    offset;

    *(volatile unsigned short *)(JO_VDP2_VRAM | jo_vdp2_vram_offset(addr)) = color;
    offset = jo_vdp2_vram_offset(addr) >> 1;
    JO_VDP2_SET(JO_VDP2_BKTAU, (offset >> 16) & 0x7);
    JO_VDP2_SET(JO_VDP2_BKTAL, offset & JO_VDP2_TABLE_ADDRESS_LOW_16BITS_MASK);
}

/** @brief Set the zoom of a normal scroll screen
 *  @param n Screen (JO_VDP2_SCREEN_NBG0 or JO_VDP2_SCREEN_NBG1)
 *  @param x Horizontal coordinate increment (JO_FIXED_1 = no zoom, JO_FIXED_2 = reduction to 1/2)
 *  @param y Vertical coordinate increment
 *  @remarks A reduction needs more VRAM accesses (the cycle patterns are updated)
 */
static void                         jo_vdp2_set_zoom(const int n, jo_fixed x, jo_fixed y)
{
    unsigned short                  ctl;
    jo_fixed                           max;

    __jo_vdp2_screens[n].zoom_x = x;
    __jo_vdp2_screens[n].zoom_y = y;
    if (n == JO_VDP2_SCREEN_NBG1 && __jo_vdp2_nbg1_native)
    {
        if (__jo_screen.hires && __jo_screen.interlace)
            x = JO_DIV_BY_2(x);
    }
    else
    {
        if (__jo_screen.hires)
            x = JO_DIV_BY_2(x);
        if (__jo_screen.interlace)
            y = JO_DIV_BY_2(y);
    }
    max = JO_MAX(x > y ? x : y, jo_vdp2_reduction(&__jo_vdp2_screens[n]));
    // Reduction above 1:1 needs the reduction enable bits (1/2 or 1/4)
    JO_ZERO(ctl);
    if (max > JO_FIXED_2)
        ctl = 2;
    else if (max > JO_FIXED_1)
        ctl = 1;
    if (n == JO_VDP2_SCREEN_NBG0)
    {
        JO_VDP2_SET(JO_VDP2_ZMXIN0, (x >> 16) & 0x7);
        JO_VDP2_SET(JO_VDP2_ZMXDN0, x & JO_VDP2_FRACTION_MASK);
        JO_VDP2_SET(JO_VDP2_ZMYIN0, (y >> 16) & 0x7);
        JO_VDP2_SET(JO_VDP2_ZMYDN0, y & JO_VDP2_FRACTION_MASK);
        JO_VDP2_SET_BITS(JO_VDP2_ZMCTL, JO_VDP2_ZOOM_REDUCTION_MASK, ctl);
    }
    else
    {
        JO_VDP2_SET(JO_VDP2_ZMXIN1, (x >> 16) & 0x7);
        JO_VDP2_SET(JO_VDP2_ZMXDN1, x & JO_VDP2_FRACTION_MASK);
        JO_VDP2_SET(JO_VDP2_ZMYIN1, (y >> 16) & 0x7);
        JO_VDP2_SET(JO_VDP2_ZMYDN1, y & JO_VDP2_FRACTION_MASK);
        JO_VDP2_SET_BITS(JO_VDP2_ZMCTL, JO_VDP2_ZOOM_REDUCTION_MASK << JO_VDP2_ZMCTL_NBG1_SHIFT, ctl << JO_VDP2_ZMCTL_NBG1_SHIFT);
    }
    jo_vdp2_update_cycle_patterns();
}

/** @brief Set the line scroll table address of a screen
 *  @param n Screen (JO_VDP2_SCREEN_NBG0 or JO_VDP2_SCREEN_NBG1)
 *  @param addr Address of the table in VRAM
 */
static void                         jo_vdp2_set_line_scroll_table(const int n, const void *addr)
{
    unsigned int                    offset;

    offset = jo_vdp2_vram_offset(addr) >> 1;
    if (n == JO_VDP2_SCREEN_NBG0)
    {
        JO_VDP2_SET(JO_VDP2_LSTA0U, (offset >> 16) & 0x7);
        JO_VDP2_SET(JO_VDP2_LSTA0L, offset & JO_VDP2_TABLE_ADDRESS_LOW_MASK);
    }
    else
    {
        JO_VDP2_SET(JO_VDP2_LSTA1U, (offset >> 16) & 0x7);
        JO_VDP2_SET(JO_VDP2_LSTA1L, offset & JO_VDP2_TABLE_ADDRESS_LOW_MASK);
    }
}

/** @brief Set the priority of a screen (Internal usage)
 *  @param screen Screen (JO_NBG0_SCREEN, etc). JO_SPRITE_SCREEN sets the 8 sprite priorities
 *  @param priority Priority (0 = hidden, 7 = top)
 */
void                                __jo_vdp2_set_priority(const jo_scroll_screen screen, const unsigned short priority)
{
    switch (screen)
    {
        case JO_NBG0_SCREEN: JO_VDP2_SET_BITS(JO_VDP2_PRINA, JO_VDP2_PRIORITY_LOW_MASK, priority); break;
        case JO_NBG1_SCREEN: JO_VDP2_SET_BITS(JO_VDP2_PRINA, JO_VDP2_PRIORITY_HIGH_MASK, priority << 8); break;
        case JO_NBG2_SCREEN: JO_VDP2_SET_BITS(JO_VDP2_PRINB, JO_VDP2_PRIORITY_LOW_MASK, priority); break;
        case JO_NBG3_SCREEN: JO_VDP2_SET_BITS(JO_VDP2_PRINB, JO_VDP2_PRIORITY_HIGH_MASK, priority << 8); break;
        case JO_RBG0_SCREEN: JO_VDP2_SET_BITS(JO_VDP2_PRIR, JO_VDP2_PRIORITY_LOW_MASK, priority); break;
        case JO_SPRITE_SCREEN:
            // Same priority for the 8 sprite priority registers
            JO_VDP2_SET_BITS(JO_VDP2_PRISA, JO_VDP2_PRIORITY_BOTH_MASK, JO_VDP2_PRIORITY_PAIR(priority, priority));
            JO_VDP2_SET_BITS(JO_VDP2_PRISB, JO_VDP2_PRIORITY_BOTH_MASK, JO_VDP2_PRIORITY_PAIR(priority, priority));
            JO_VDP2_SET_BITS(JO_VDP2_PRISC, JO_VDP2_PRIORITY_BOTH_MASK, JO_VDP2_PRIORITY_PAIR(priority, priority));
            JO_VDP2_SET_BITS(JO_VDP2_PRISD, JO_VDP2_PRIORITY_BOTH_MASK, JO_VDP2_PRIORITY_PAIR(priority, priority));
            break;
        default: break;
    }
}

unsigned short                      __jo_vdp2_get_priority(const jo_scroll_screen screen)
{
    switch (screen)
    {
        case JO_NBG0_SCREEN: return (JO_VDP2_GET(JO_VDP2_PRINA) & JO_VDP2_PRIORITY_LOW_MASK);
        case JO_NBG1_SCREEN: return ((JO_VDP2_GET(JO_VDP2_PRINA) >> 8) & JO_VDP2_PRIORITY_LOW_MASK);
        case JO_NBG2_SCREEN: return (JO_VDP2_GET(JO_VDP2_PRINB) & JO_VDP2_PRIORITY_LOW_MASK);
        case JO_NBG3_SCREEN: return ((JO_VDP2_GET(JO_VDP2_PRINB) >> 8) & JO_VDP2_PRIORITY_LOW_MASK);
        case JO_RBG0_SCREEN: return (JO_VDP2_GET(JO_VDP2_PRIR) & JO_VDP2_PRIORITY_LOW_MASK);
        // (the priority register 0 of the sprites)
        case JO_SPRITE_SCREEN: return (JO_VDP2_GET(JO_VDP2_PRISA) & JO_VDP2_PRIORITY_LOW_MASK);
        default: return (0);
    }
}

void                                __jo_vdp2_get_sprite_priorities(unsigned short * const registers)
{
    registers[0] = JO_VDP2_GET(JO_VDP2_PRISA);
    registers[1] = JO_VDP2_GET(JO_VDP2_PRISB);
    registers[2] = JO_VDP2_GET(JO_VDP2_PRISC);
    registers[3] = JO_VDP2_GET(JO_VDP2_PRISD);
}

void                                __jo_vdp2_set_sprite_priorities(const unsigned short * const registers)
{
    JO_VDP2_SET(JO_VDP2_PRISA, registers[0]);
    JO_VDP2_SET(JO_VDP2_PRISB, registers[1]);
    JO_VDP2_SET(JO_VDP2_PRISC, registers[2]);
    JO_VDP2_SET(JO_VDP2_PRISD, registers[3]);
}

/*
████████╗██╗   ██╗
╚══██╔══╝██║   ██║
   ██║   ██║   ██║
   ██║   ╚██╗ ██╔╝
   ██║    ╚████╔╝
   ╚═╝     ╚═══╝
*/

# define JO_VDP2_TV_HRESO               (__jo_screen.width == 352 ? 1 : __jo_screen.width == 640 ? 2 : __jo_screen.width == 704 ? 3 : 0)
# define JO_VDP2_TV_VRESO               (__jo_screen.background_height == 240 ? 1 : __jo_screen.background_height == 256 ? 2 : 0)

/** @brief The TV mode of the screen (display off), the type of the sprites (8 bits in hi-res) and the zoom of NBG0 and NBG1 */
/** @brief The palette of the sprites in hi-res (see jo_core_set_screen_palette()) */
static int                          __jo_vdp2_screen_palette = 0;

static void                         jo_vdp2_set_tv_mode(void)
{
    __jo_vdp2_tvmd = (JO_VDP2_TV_VRESO << JO_VDP2_TVMD_VRESO_SHIFT) | JO_VDP2_TV_HRESO;
    if (__jo_vdp2_border_back_color)
        __jo_vdp2_tvmd |= JO_VDP2_TVMD_BORDER_BACK_COLOR;
    if (__jo_screen.interlace)
        __jo_vdp2_tvmd |= JO_VDP2_TVMD_DOUBLE_DENSITY;
    else if (__jo_screen.single_interlace)
        __jo_vdp2_tvmd |= JO_VDP2_TVMD_SINGLE_DENSITY;
    if (__jo_screen.hires)
        JO_VDP2_SET_BITS(JO_VDP2_SPCTL, JO_VDP2_SPCTL_MIXED_COLOR | JO_VDP2_SPCTL_TYPE_MASK, __jo_vdp2_hires_sprite_type);
    else
        JO_VDP2_SET_BITS(JO_VDP2_SPCTL, JO_VDP2_SPCTL_MIXED_COLOR | JO_VDP2_SPCTL_TYPE_MASK, JO_VDP2_SPCTL_MIXED_COLOR | __jo_vdp2_sprite_type);
    JO_VDP2_SET_BITS(JO_VDP2_CRAOFB, JO_VDP2_CRAOFB_SPRITE_OFFSET_MASK, JO_VDP2_CRAOFB_SPRITE_OFFSET(__jo_screen.hires ? __jo_vdp2_screen_palette : 0));
    jo_vdp2_set_zoom(JO_VDP2_SCREEN_NBG0, __jo_vdp2_screens[JO_VDP2_SCREEN_NBG0].zoom_x, __jo_vdp2_screens[JO_VDP2_SCREEN_NBG0].zoom_y);
    jo_vdp2_set_zoom(JO_VDP2_SCREEN_NBG1, __jo_vdp2_screens[JO_VDP2_SCREEN_NBG1].zoom_x, __jo_vdp2_screens[JO_VDP2_SCREEN_NBG1].zoom_y);
}

/** @brief Turn the display on or off (Internal usage)
 *  @param on true to turn the display on
 */
void                                __jo_vdp2_set_tv_display(const bool on)
{
    JO_VDP2_SET(JO_VDP2_TVMD, on ? (__jo_vdp2_tvmd | JO_VDP2_TVMD_DISPLAY) : __jo_vdp2_tvmd);
}

/*
██████╗  ██████╗ ████████╗ █████╗ ████████╗██╗ ██████╗ ███╗   ██╗
██╔══██╗██╔═══██╗╚══██╔══╝██╔══██╗╚══██╔══╝██║██╔═══██╗████╗  ██║
██████╔╝██║   ██║   ██║   ███████║   ██║   ██║██║   ██║██╔██╗ ██║
██╔══██╗██║   ██║   ██║   ██╔══██║   ██║   ██║██║   ██║██║╚██╗██║
██║  ██║╚██████╔╝   ██║   ██║  ██║   ██║   ██║╚██████╔╝██║ ╚████║
╚═╝  ╚═╝ ╚═════╝    ╚═╝   ╚═╝  ╚═╝   ╚═╝   ╚═╝ ╚═════╝ ╚═╝  ╚═══╝

The plane drawn is the local XY plane of the current 3D matrix. For a screen
pixel (h, v) relative to the screen center, the ray d = (h, v, f) (f is the
projection distance) hits the plane at:
    plane(x, y) = R^-1 d * (t.z / (R^-1 d).z) - t.xy     (t = R^-1 * translation)
The VDP2 computes X = k * (A h + B v - C f) + Xp, so the numerators go into
the rotation parameters A..F and the 1 / depth part goes into the coefficient
table: k(KA) = 128 / (e - 16384) where e is the table entry, and KA (linear
in h and v) is set through KAst, dKAst and dKAx. Entries below 16386 are
marked transparent (coefficient MSB): with the coefficient parameter mode the
VDP2 then displays the parameter B plane instead (used for skies above the horizon).
*/

# define JO_VDP2_RPARAM_SIZE            (0x80)
# define JO_VDP2_KTABLE_ENTRIES         (32640)
# define JO_VDP2_KTABLE_ORIGIN          (16384)
# define JO_VDP2_KTABLE_SCALE           (128)
/** @brief Coefficient table entry: transparent pixel (MSB) */
# define JO_VDP2_KTABLE_TRANSPARENT     (0xFF000000)
/** @brief Coefficient table entry: coefficient bits (signed 8.16) */
# define JO_VDP2_KTABLE_VALUE_MASK      (0x00FFFFFF)
/** @brief KTAOF: coefficient table address offset bits */
# define JO_VDP2_KTAOF_MASK             (0x7)
/** @brief KTAOF value: coefficient table address offset (in 256 KB) */
# define JO_VDP2_KTABLE_ADDRESS_OFFSET(VRAM_OFFSET)  (((VRAM_OFFSET) >> 18) & JO_VDP2_KTAOF_MASK)
/** @brief Rotation parameter values: sign extended, the 6 low bits are not used */
# define JO_VDP2_ROTATION_VALUE_MASK    (0xFFFFFFC0)
/** @brief The values of the matrix of a rotation parameter: 3 bits of integer and a sign in the VDP2, beyond they wrap */
# define JO_VDP2_ROTATION_MATRIX_LIMIT  (8 * JO_FIXED_1)
/** @brief KTCTL: coefficient table enabled */
# define JO_VDP2_KTCTL_ENABLE           (1 << 0)
/** @brief KTCTL value of a rotation parameter (coefficient table enabled, 2 words coefficients, coefficient mode 0)
 *  @remarks The coefficients are not used as line color screen data: the line color of the transparent lines
 *           (above the horizon) was displayed
 */
# define JO_VDP2_KTCTL_VALUE            (JO_VDP2_KTCTL_ENABLE)
/** @brief KTCTL bits of a rotation parameter (the bits of the parameter B are shifted by 8) */
# define JO_VDP2_KTCTL_PARAMETER_MASK   (0x1F)
/** @brief Size of a plane of the rotation scroll screen in pixels (plane size 1 x 1 page of 64 x 64 cells) */
# define JO_VDP2_PLANE_PIXELS           (512)

static jo_vdp2_rotation_parameter   __jo_vdp2_rparams[2];
static volatile bool                __jo_vdp2_rparams_dirty = false;
static unsigned int                 __jo_vdp2_rparams_offset = 0;
static unsigned int                 __jo_vdp2_ktable_offset[2] = {0, 0};

/** @brief The depths of RBG0 with RBG1 (see jo_vdp2_set_pair_columns()): rows of a column of the screen, one after the other. The VDP2
 *  reads a depth for each pixel, the rows far from the middle have no pixel (RBG1 is seen) */
# define JO_VDP2_PAIR_ROWS                  (8)
/** @brief The tables in RAM: waiting for their image (3 at most), being made */
# define JO_VDP2_PAIR_TABLES                (4)
/** @brief The fraction of KAst: the step from a line to the next one is rounded to 1 / 1024 */
# define JO_VDP2_PAIR_ROW_MARGIN            (JO_FIXED_1 / 64)

typedef unsigned int                jo_vdp2_pair_columns[JO_VDP2_PAIR_COLUMNS][JO_VDP2_PAIR_ROWS];

typedef struct
{
    jo_vdp2_pair_columns            columns;
    unsigned int                    lines[JO_VDP2_PAIR_LINES];
}                                   jo_vdp2_pair_depths;

/** @brief In the VRAM, in a bank of its own. The VDP2 reads this bank for each pixel: the CPUs would wait for whole images to write in it,
 *  so the columns are copied in the VBLANK of their image */
static jo_vdp2_pair_depths          *__jo_vdp2_pair_depths = JO_NULL;
static jo_vdp2_pair_columns         *__jo_vdp2_pair_tables = JO_NULL;
static int                          __jo_vdp2_pair_table = 0;
/** @brief The columns set by the current frame */
static const unsigned int           *__jo_vdp2_frame_pair_columns = JO_NULL;

/** @brief States of the frames waiting for their image (see __jo_vdp2_end_frame()): the CPUs are 2 to 3 frames ahead of
 *  the image displayed at most */
# define JO_VDP2_FRAME_STATES               (4)

/** @brief What a frame changed in the VDP2 (applied with its image) */
typedef struct
{
    unsigned int                    tag;            // Frame (see __jo_vdp1_frame_tag())
    unsigned int                    dirty;          // Registers (bits of jo_vdp2_frame_register())
    bool                            rparams;        // The rotation parameters
    const jo_color                  *all_colors;    // JO_NULL, or the ones of jo_vdp2_set_all_colors()
    const unsigned int              *pair_columns;
    unsigned int                    colors_end;     // Colors (jo_palette_set_colors()) until this counter
    unsigned int                    cells_end;      // Text (jo_printf()) until this counter
    unsigned short                  registers[JO_VDP2_FRAME_REGISTERS];
    jo_vdp2_rotation_parameter      rparam[2];
}                                   jo_vdp2_frame_state;

static jo_vdp2_frame_state          __jo_vdp2_frame_states[JO_VDP2_FRAME_STATES];
/** @brief The states waiting: the oldest one, their count (written with the interrupts masked, read in the VBLANK) */
static unsigned int                 __jo_vdp2_frame_first = 0;
static unsigned int                 __jo_vdp2_frame_count = 0;
/** @brief Frame of the last state applied (see __jo_vdp2_applied_frame_tag()) */
static volatile unsigned int        __jo_vdp2_frame_applied = 0;

/** @brief The rotation parameters were changed: copied to the VRAM at the next VBLANK, or with the image of the frame */
static void                         jo_vdp2_rparams_changed(void)
{
    unsigned int                    sr;

    sr = __jo_core_disable_interrupts();
    if (jo_vdp2_in_frame(sr))
    {
        __jo_vdp2_frame_rparams = true;
        // (the parameters set before the frame and not copied yet: replaced by the ones of the frame)
        __jo_vdp2_rparams_dirty = false;
    }
    else
        __jo_vdp2_rparams_dirty = true;
    __jo_core_restore_interrupts(sr);
}

/** @brief The rotation parameters waiting are not copied (the table moves or is freed: see jo_vdp2_disable_rbg0()) */
static void                         jo_vdp2_rparams_forget(void)
{
    unsigned int                    sr;
    int                             i;

    sr = __jo_core_disable_interrupts();
    __jo_vdp2_rparams_dirty = false;
    __jo_vdp2_frame_rparams = false;
    for (JO_ZERO(i); i < JO_VDP2_FRAME_STATES; ++i)
        __jo_vdp2_frame_states[i].rparams = false;
    __jo_core_restore_interrupts(sr);
}

/** @brief The registers set until jo_vdp2_now_end() are written at once, also in a frame (the VDP2 must stop reading a
 *  table before it is freed)
 *  @return The state to give to jo_vdp2_now_end()
 */
static bool                         jo_vdp2_now_begin(void)
{
    bool                            was;

    was = __jo_vdp2_now;
    __jo_vdp2_now = true;
    return (was);
}

/** @brief Write the registers set since jo_vdp2_now_begin(); the frames waiting for their image forget them (they would
 *  apply their old values again: a table freed read again)
 *  @param was The value returned by jo_vdp2_now_begin()
 */
static void                         jo_vdp2_now_end(const bool was)
{
    unsigned int                    sr;
    int                             i;

    sr = __jo_core_disable_interrupts();
    __jo_vdp2_now = was;
    __jo_vdp2_frame_dirty &= ~__jo_vdp2_now_bits;
    for (JO_ZERO(i); i < JO_VDP2_FRAME_STATES; ++i)
        __jo_vdp2_frame_states[i].dirty &= ~__jo_vdp2_now_bits;
    JO_ZERO(__jo_vdp2_now_bits);
    jo_vdp2_commit();
    __jo_core_restore_interrupts(sr);
}

/** @brief The registers and the rotation parameters waiting for the image of a frame are applied at the next VBLANK
 *  (a change of the screen mode: the images drawn before it are not displayed in the new mode)
 */
static void                         jo_vdp2_frames_at_next_vblank(void)
{
    unsigned int                    sr;
    unsigned int                    bits;
    unsigned int                    index;
    bool                            rparams;
    int                             n;
    int                             i;

    sr = __jo_core_disable_interrupts();
    bits = __jo_vdp2_frame_dirty;
    rparams = __jo_vdp2_frame_rparams;
    for (JO_ZERO(i); i < JO_VDP2_FRAME_STATES; ++i)
    {
        bits |= __jo_vdp2_frame_states[i].dirty;
        rparams |= __jo_vdp2_frame_states[i].rparams;
        JO_ZERO(__jo_vdp2_frame_states[i].dirty);
        __jo_vdp2_frame_states[i].rparams = false;
    }
    JO_ZERO(__jo_vdp2_frame_dirty);
    __jo_vdp2_frame_rparams = false;
    for (JO_ZERO(n); bits; ++n, bits >>= 1)
        if (bits & 1)
            for (JO_ZERO(i); i < jo_vdp2_frame_register_count(n); ++i)
            {
                index = jo_vdp2_frame_register_index(n) + (unsigned int)i;
                __jo_vdp2_dirty[index >> 5] |= __jo_bits[index & 31];
            }
    if (rparams)
        __jo_vdp2_rparams_dirty = true;
    __jo_core_restore_interrupts(sr);
}

void                                __jo_vdp2_end_frame(void)
{
    jo_vdp2_frame_state             *state;
    unsigned int                    sr;
    unsigned int                    bits;
    int                             n;
    int                             i;

    if (!__jo_vdp2_frame_dirty && !__jo_vdp2_frame_rparams && __jo_vdp2_frame_pair_columns == JO_NULL && !__jo_vdp2_frame_cram && !__jo_vdp2_frame_text)
        return;
    sr = __jo_core_disable_interrupts();
    if (__jo_vdp2_frame_count < JO_VDP2_FRAME_STATES)
    {
        state = &__jo_vdp2_frame_states[(__jo_vdp2_frame_first + __jo_vdp2_frame_count) & (JO_VDP2_FRAME_STATES - 1)];
        JO_ZERO(state->dirty);
        state->rparams = false;
        state->all_colors = JO_NULL;
        state->pair_columns = JO_NULL;
        ++__jo_vdp2_frame_count;
    }
    else
    {
        // (the VDP1 more than JO_VDP2_FRAME_STATES frames behind the CPUs: the newest state waits for this frame too)
        state = &__jo_vdp2_frame_states[(__jo_vdp2_frame_first + JO_VDP2_FRAME_STATES - 1) & (JO_VDP2_FRAME_STATES - 1)];
    }
    state->tag = __jo_vdp1_frame_tag();
    state->dirty |= __jo_vdp2_frame_dirty;
    for (JO_ZERO(n), bits = __jo_vdp2_frame_dirty; bits; ++n, bits >>= 1)
        if (bits & 1)
            for (JO_ZERO(i); i < jo_vdp2_frame_register_count(n); ++i)
                state->registers[jo_vdp2_frame_register_slot(n) + i] = __jo_vdp2_shadow[jo_vdp2_frame_register_index(n) + i];
    if (__jo_vdp2_frame_rparams)
    {
        state->rparams = true;
        jo_memcpy(state->rparam, __jo_vdp2_rparams, sizeof(state->rparam));
    }
    if (__jo_vdp2_frame_pair_columns != JO_NULL)
        state->pair_columns = __jo_vdp2_frame_pair_columns;
    __jo_vdp2_frame_pair_columns = JO_NULL;
    if (__jo_vdp2_frame_all_colors != JO_NULL)
        state->all_colors = __jo_vdp2_frame_all_colors;
    __jo_vdp2_frame_all_colors = JO_NULL;
    state->colors_end = __jo_vdp2_colors_head;
    state->cells_end = __jo_vdp2_cells_head;
    JO_ZERO(__jo_vdp2_frame_dirty);
    __jo_vdp2_frame_rparams = false;
    __jo_vdp2_frame_cram = false;
    __jo_vdp2_frame_text = false;
    __jo_core_restore_interrupts(sr);
}

/** @brief Write the colors waiting for their image (see __jo_vdp2_frame_colors)
 *  @param end Until this counter (the colors already written before it: nothing)
 *  @remarks Called during VBLANK-IN, or with the interrupts masked
 */
static void                         jo_vdp2_apply_colors(const unsigned int end)
{
    const jo_vdp2_frame_color       *entry;

    for (; (int)(end - __jo_vdp2_colors_tail) > 0; ++__jo_vdp2_colors_tail)
    {
        entry = &__jo_vdp2_frame_colors[__jo_vdp2_colors_tail & (JO_VDP2_FRAME_COLORS - 1)];
        ((volatile jo_color *)JO_VDP2_CRAM)[entry->index] = entry->color;
    }
}

static void                         jo_vdp2_write_all_colors(const jo_color * const colors)
{
    volatile unsigned int           *cram;
    const unsigned int              *source;
    const unsigned int              *end;

    cram = (volatile unsigned int *)JO_VDP2_CRAM;
    // (written by the 2 CPUs: not through the cache)
    source = (const unsigned int *)JO_CACHE_THROUGH(colors);
    for (end = source + JO_VDP2_ALL_COLORS / 2; source < end; source += 4, cram += 4)
    {
        cram[0] = source[0];
        cram[1] = source[1];
        cram[2] = source[2];
        cram[3] = source[3];
    }
}

void                                jo_vdp2_set_all_colors(const jo_color * const colors)
{
    unsigned int                    sr;

    sr = __jo_core_disable_interrupts();
    if (jo_vdp2_in_frame(sr))
    {
        __jo_vdp2_frame_all_colors = colors;
        __jo_vdp2_frame_cram = true;
    }
    else
        jo_vdp2_write_all_colors(colors);
    __jo_core_restore_interrupts(sr);
}

/** @brief Apply the states of the frames displayed from this field (see __jo_vdp2_end_frame())
 *  @remarks Called during VBLANK-IN, after the VDP1 (see __jo_vdp1_displayed_frame_changed())
 */
static void                         jo_vdp2_frame_vblank(void)
{
    const jo_vdp2_frame_state       *state;
    const unsigned int              *pair_columns;
    unsigned int                    tag;
    unsigned int                    bits;
    int                             n;
    int                             i;

    if (__jo_vdp2_frame_count == 0 || !__jo_vdp1_displayed_frame_changed(&tag))
        return;
    pair_columns = JO_NULL;
    // The states of this frame and of the frames before it (a frame whose image was never displayed: with the next one)
    while (__jo_vdp2_frame_count > 0)
    {
        state = &__jo_vdp2_frame_states[__jo_vdp2_frame_first];
        if ((int)(state->tag - tag) > 0)
            break;
        for (JO_ZERO(n), bits = state->dirty; bits; ++n, bits >>= 1)
            if (bits & 1)
                for (JO_ZERO(i); i < jo_vdp2_frame_register_count(n); ++i)
                    ((volatile unsigned short *)JO_VDP2_REG)[jo_vdp2_frame_register_index(n) + i] =
                        state->registers[jo_vdp2_frame_register_slot(n) + i];
        if (state->rparams && rbg0_rtable != JO_NULL)
            jo_memcpy((void *)(JO_VDP2_VRAM + __jo_vdp2_rparams_offset), state->rparam, 2 * JO_VDP2_RPARAM_SIZE);
        if (state->pair_columns != JO_NULL)
            pair_columns = state->pair_columns;
        if (state->all_colors != JO_NULL)
            jo_vdp2_write_all_colors(state->all_colors);
        jo_vdp2_apply_colors(state->colors_end);
#ifdef JO_COMPILE_WITH_PRINTF_SUPPORT
        jo_vdp2_apply_text(state->cells_end);
#endif
        __jo_vdp2_frame_applied = state->tag;
        __jo_vdp2_frame_first = (__jo_vdp2_frame_first + 1) & (JO_VDP2_FRAME_STATES - 1);
        --__jo_vdp2_frame_count;
    }
    if (pair_columns != JO_NULL && __jo_vdp2_pair_depths != JO_NULL)
        jo_dma_copy(pair_columns, __jo_vdp2_pair_depths->columns, sizeof(__jo_vdp2_pair_depths->columns));
}

#ifdef JO_PC
_Bool                               __jo_pc_next_screens(unsigned short *registers, void *turned)
{
    const jo_vdp2_frame_state       *state;
    unsigned int                    bits;
    int                             n;
    int                             i;

    state = &__jo_vdp2_frame_states[__jo_vdp2_frame_first];
    if (__jo_vdp2_frame_count == 0 || state->tag != __jo_pc_shown_frame() + 1 || state->pair_columns != JO_NULL)
        return (false);
    for (JO_ZERO(n), bits = state->dirty; bits; ++n, bits >>= 1)
        if (bits & 1)
            for (JO_ZERO(i); i < jo_vdp2_frame_register_count(n); ++i)
                registers[jo_vdp2_frame_register_index(n) + i] = state->registers[jo_vdp2_frame_register_slot(n) + i];
    if (state->rparams)
        jo_memcpy(turned, state->rparam, 2 * JO_VDP2_RPARAM_SIZE);
    return (true);
}
#endif

void                                __jo_vdp2_set_colors(const unsigned int index, const jo_color * const colors, const int count)
{
#ifdef JO_DEBUG
    static bool                     reported = false;
#endif
    jo_vdp2_frame_color             *entry;
    unsigned int                    sr;
    int                             i;

    if (__jo_vdp2_frame_colors == JO_NULL && __jo_core_frame_open)
        __jo_vdp2_frame_colors = (jo_vdp2_frame_color *)jo_malloc(JO_VDP2_FRAME_COLORS * sizeof(*__jo_vdp2_frame_colors));
    sr = __jo_core_disable_interrupts();
    if (!jo_vdp2_in_frame(sr) || __jo_vdp2_frame_colors == JO_NULL ||
        __jo_vdp2_colors_head - __jo_vdp2_colors_tail + (unsigned int)count > JO_VDP2_FRAME_COLORS)
    {
#ifdef JO_DEBUG
        if (!reported && __jo_vdp2_frame_colors != JO_NULL && jo_vdp2_in_frame(sr))
        {
            reported = true;
            __jo_core_restore_interrupts(sr);
            jo_core_error("jo_palette_set_colors(): more than %d colors wait for their image", JO_VDP2_FRAME_COLORS);
            sr = __jo_core_disable_interrupts();
        }
#endif
        // Out of a frame (or the ring full): at once, after the colors still waiting (they would cover the new ones with
        // their image)
        if (__jo_vdp2_frame_colors != JO_NULL)
            jo_vdp2_apply_colors(__jo_vdp2_colors_head);
        for (JO_ZERO(i); i < count; ++i)
            ((volatile jo_color *)JO_VDP2_CRAM)[index + i] = colors[i];
        __jo_core_restore_interrupts(sr);
        return;
    }
    for (JO_ZERO(i); i < count; ++i)
    {
        entry = &__jo_vdp2_frame_colors[(__jo_vdp2_colors_head + i) & (JO_VDP2_FRAME_COLORS - 1)];
        entry->index = (unsigned short)(index + i);
        entry->color = colors[i];
    }
    __jo_vdp2_colors_head += count;
    __jo_vdp2_frame_cram = true;
    __jo_core_restore_interrupts(sr);
}

unsigned int                        __jo_vdp2_applied_frame_tag(void)
{
    // (read by the slave CPU too: not in its cache)
    return (JO_SHARED(__jo_vdp2_frame_applied));
}

/** @brief Format a value for the rotation parameter table
 *  @param v Fixed number
 *  @return Value with the 6 low bits cleared
 */
static  __jo_force_inline unsigned int  jo_vdp2_rotation_value(const jo_fixed v)
{
    return (((unsigned int)v) & JO_VDP2_ROTATION_VALUE_MASK);
}

/** @brief Set a rotation parameter to the identity (no rotation, no scaling)
 *  @param p Rotation parameter
 *  @param ktable_offset VRAM offset of the coefficient table
 */
static void                         jo_vdp2_set_default_rotation_parameter(jo_vdp2_rotation_parameter *p, const unsigned int ktable_offset)
{
    jo_memset(p, 0, sizeof(*p));
    // The rotation screens are computed for 1 pixel out of 2 in hi-res and for the lines of a field in double density
    // interlace: the screen steps are in pixels of the screen
    p->dyst = __jo_screen.interlace ? JO_FIXED_2 : JO_FIXED_1;
    p->dx = __jo_screen.hires ? JO_FIXED_2 : JO_FIXED_1;
    p->matrix[0] = JO_FIXED_1;
    p->matrix[4] = JO_FIXED_1;
    p->px = p->cx = __jo_screen.width_2;
    p->py = p->cy = __jo_screen.height_2;
    p->pz = p->cz = __jo_vdp1_projection_distance >> 16;
    p->kx = JO_FIXED_1;
    p->ky = JO_FIXED_1;
    p->kast = (ktable_offset >> 2) << 16;
}

/** @brief Copy the modified rotation parameters to the VRAM
 *  @remarks Called during VBLANK-IN
 */
static void                         jo_vdp2_rotation_vblank(void)
{
    // (no table: RBG0 disabled, see jo_vdp2_disable_rbg0())
    if (!__jo_vdp2_rparams_dirty || rbg0_rtable == JO_NULL)
        return;
    __jo_vdp2_rparams_dirty = false;
    jo_memcpy((void *)(JO_VDP2_VRAM + __jo_vdp2_rparams_offset), &__jo_vdp2_rparams[0], JO_VDP2_RPARAM_SIZE);
    jo_memcpy((void *)(JO_VDP2_VRAM + __jo_vdp2_rparams_offset + JO_VDP2_RPARAM_SIZE), &__jo_vdp2_rparams[1], JO_VDP2_RPARAM_SIZE);
}

/** @brief Initialize the rotation parameter table
 *  @param addr Address of the table in VRAM (0x80 bytes per parameter)
 */
JO_LOW_WORK_RAM_CODE
static void                         jo_vdp2_init_rotation_parameters(void *addr)
{
    unsigned int                    offset;

    // (the parameters of the frames waiting: for the table before)
    jo_vdp2_rparams_forget();
    __jo_vdp2_rparams_offset = jo_vdp2_vram_offset(addr);
    jo_vdp2_set_default_rotation_parameter(&__jo_vdp2_rparams[0], __jo_vdp2_ktable_offset[0]);
    jo_vdp2_set_default_rotation_parameter(&__jo_vdp2_rparams[1], __jo_vdp2_ktable_offset[1]);
    jo_memcpy((void *)(JO_VDP2_VRAM + __jo_vdp2_rparams_offset), &__jo_vdp2_rparams[0], JO_VDP2_RPARAM_SIZE);
    jo_memcpy((void *)(JO_VDP2_VRAM + __jo_vdp2_rparams_offset + JO_VDP2_RPARAM_SIZE), &__jo_vdp2_rparams[1], JO_VDP2_RPARAM_SIZE);
    offset = __jo_vdp2_rparams_offset >> 1;
    JO_VDP2_SET(JO_VDP2_RPTAU, (offset >> 16) & 0x7);
    JO_VDP2_SET(JO_VDP2_RPTAL, offset & JO_VDP2_TABLE_ADDRESS_LOW_MASK);
}

/** @brief First visible entry of the coefficient table (see jo_vdp2_set_rbg0_far_limit()) */
static unsigned int                 __jo_vdp2_ktable_first_entry = JO_VDP2_KTABLE_ORIGIN + 2;

/** @brief Fill entries of the coefficient table used for the perspective of the rotation scroll screen
 *  @param addr Address of the table in VRAM
 *  @param from First entry
 *  @param to After the last entry
 *  @remarks Entry e gives the coefficient 128 / (e - 16384), entries below 16386 are transparent
 */
static void                         jo_vdp2_make_coefficient_entries(void *addr, const unsigned int from, const unsigned int to)
{
    volatile unsigned int           *table;
    register unsigned int           e;
    unsigned int                    d;
    unsigned int                    q;
    int                             r;

    table = (volatile unsigned int *)(JO_VDP2_VRAM + jo_vdp2_vram_offset(addr));
    for (e = from; e < to && e < __jo_vdp2_ktable_first_entry; ++e)
        table[e] = JO_VDP2_KTABLE_TRANSPARENT;
    // The quotient K / d (K = 128 in 16.16) of a divisor from the quotient q and the remainder r of the divisor before:
    // K = q (d - 1) + r = q d + (r - q), the quotient goes down by K / d^2 (under 3 from d = 2048) when r - q is negative.
    // The division unit (39 cycles) for the first entry and the small divisors: the table took 43 ms
    JO_ZERO(q);
    JO_ZERO(r);
    for (; e < to; ++e)
    {
        d = e - JO_VDP2_KTABLE_ORIGIN;
        if (d < 2048 || q == 0)
        {
            // 32 bits / 32 bits with the division unit (the values are positive)
            JO_SH2_DVSR = d;
            JO_SH2_START_DIV32(JO_INT_TO_FIXED(JO_VDP2_KTABLE_SCALE));
            q = (unsigned int)JO_SH2_QUOTIENT;
            r = (int)(JO_INT_TO_FIXED(JO_VDP2_KTABLE_SCALE) - q * d);
        }
        else
        {
            r -= (int)q;
            while (r < 0)
            {
                --q;
                r += (int)d;
            }
        }
        table[e] = q & JO_VDP2_KTABLE_VALUE_MASK;
    }
}

/** @brief Fill the whole coefficient table (see jo_vdp2_make_coefficient_entries())
 *  @param addr Address of the table in VRAM
 */
static void                         jo_vdp2_make_coefficient_table(void *addr)
{
    jo_vdp2_make_coefficient_entries(addr, 0, JO_VDP2_KTABLE_ENTRIES);
}

/** @brief Use the coefficient table for both rotation parameters
 *  @param addr Address of the table in VRAM
 */
static void                         jo_vdp2_set_coefficient_table(void *addr)
{
    __jo_vdp2_ktable_offset[0] = jo_vdp2_vram_offset(addr);
    __jo_vdp2_ktable_offset[1] = __jo_vdp2_ktable_offset[0];
    JO_VDP2_SET(JO_VDP2_KTCTL, (JO_VDP2_KTCTL_VALUE << 8) | JO_VDP2_KTCTL_VALUE);
    JO_VDP2_SET_BITS(JO_VDP2_KTAOF, JO_VDP2_KTAOF_MASK | (JO_VDP2_KTAOF_MASK << 8),
                     (JO_VDP2_KTABLE_ADDRESS_OFFSET(__jo_vdp2_ktable_offset[1]) << 8) | JO_VDP2_KTABLE_ADDRESS_OFFSET(__jo_vdp2_ktable_offset[0]));
}

/** @brief 64 bits signed division with the SH-2 division unit
 *  @param n Dividend
 *  @param d Divisor
 *  @return n / d (rounded toward zero, like the C division)
 *  @remarks The division unit is used when the quotient fits in 32 bits (39 cycles), otherwise the libgcc (__divdi3, slow)
 */
static long long                    jo_vdp2_div64(const long long n, const long long d)
{
    long long                       an;
    long long                       ad;

    an = n < 0 ? -n : n;
    ad = d < 0 ? -d : d;
    // |n| < |d| * 2^31: the quotient fits in 32 bits
    if (d != 0 && ad <= 0x7fffffffLL && (an >> 31) < ad)
    {
        JO_SH2_DVSR = (int)d;
        JO_SH2_DVDNTH = (int)(n >> 32);
        JO_SH2_DVDNTL = (int)n;
        return ((long long)(int)JO_SH2_QUOTIENT);
    }
    return (n / d);
}

/** @brief Invert the 3x3 part of a matrix
 *  @param m Matrix (12 values, axes then translation)
 *  @param inv Inverted matrix (output)
 *  @return false if the matrix cannot be inverted
 */
static bool                         jo_vdp2_invert_matrix(const jo_fixed *m, jo_fixed inv[3][3])
{
    // m: column major (m[0..2] = image of X, m[3..5] = Y, m[6..8] = Z) -> matrix M[r][c] = m[c * 3 + r]
    long long                       a[3][3];
    long long                       det;
    register int                    r;
    register int                    c;

    for (JO_ZERO(r); r < 3; ++r)
        for (JO_ZERO(c); c < 3; ++c)
            a[r][c] = m[c * 3 + r];
    det = (a[0][0] * ((a[1][1] * a[2][2] - a[1][2] * a[2][1]) >> 16)
         - a[0][1] * ((a[1][0] * a[2][2] - a[1][2] * a[2][0]) >> 16)
         + a[0][2] * ((a[1][0] * a[2][1] - a[1][1] * a[2][0]) >> 16)) >> 16;
    if (det == 0)
        return (false);
    inv[0][0] = (jo_fixed)jo_vdp2_div64(((a[1][1] * a[2][2] - a[1][2] * a[2][1]) >> 16) << 16, det);
    inv[0][1] = (jo_fixed)jo_vdp2_div64(((a[0][2] * a[2][1] - a[0][1] * a[2][2]) >> 16) << 16, det);
    inv[0][2] = (jo_fixed)jo_vdp2_div64(((a[0][1] * a[1][2] - a[0][2] * a[1][1]) >> 16) << 16, det);
    inv[1][0] = (jo_fixed)jo_vdp2_div64(((a[1][2] * a[2][0] - a[1][0] * a[2][2]) >> 16) << 16, det);
    inv[1][1] = (jo_fixed)jo_vdp2_div64(((a[0][0] * a[2][2] - a[0][2] * a[2][0]) >> 16) << 16, det);
    inv[1][2] = (jo_fixed)jo_vdp2_div64(((a[0][2] * a[1][0] - a[0][0] * a[1][2]) >> 16) << 16, det);
    inv[2][0] = (jo_fixed)jo_vdp2_div64(((a[1][0] * a[2][1] - a[1][1] * a[2][0]) >> 16) << 16, det);
    inv[2][1] = (jo_fixed)jo_vdp2_div64(((a[0][1] * a[2][0] - a[0][0] * a[2][1]) >> 16) << 16, det);
    inv[2][2] = (jo_fixed)jo_vdp2_div64(((a[0][0] * a[1][1] - a[0][1] * a[1][0]) >> 16) << 16, det);
    return (true);
}

/** @brief Compute a rotation parameter from the current 3D matrix
 *  @param parameter 0: rotation parameter A, 1: rotation parameter B
 *  @param use_scroll_format_matrix Convert the matrix to the scroll format
 *  @remarks The plane drawn is the local XY plane of the current matrix
 *  @remarks The table is copied to the VRAM during the next VBLANK (by a frame callback: with the image of the frame)
 */
static void                         jo_vdp2_set_rotation_matrix(const int parameter, const bool use_scroll_format_matrix)
{
    jo_fixed                           m[12];
    jo_fixed                           inv[3][3];
    jo_fixed                           t[3];
    jo_fixed                           scale;
    jo_fixed                           f;
    jo_fixed                           cx;
    jo_fixed                           cy;
    long long                       q;
    long long                       ka;
    jo_vdp2_rotation_parameter      *p;
    register int                    i;
    unsigned int                    kt;

#ifdef JO_COMPILE_WITH_3D_SUPPORT
    jo_3d_get_matrix(m);
#else
    jo_memset(m, 0, sizeof(m));
    m[0] = JO_FIXED_1;
    m[4] = JO_FIXED_1;
    m[8] = JO_FIXED_1;
#endif
    if (!jo_vdp2_invert_matrix(m, inv))
    {
#ifdef JO_DEBUG
        jo_core_error("The current matrix can't be inverted (null scale?)");
#endif
        return;
    }
    // Plane local translation
    for (JO_ZERO(i); i < 3; ++i)
        t[i] = jo_fixed_mult(inv[i][0], m[9]) + jo_fixed_mult(inv[i][1], m[10]) + jo_fixed_mult(inv[i][2], m[11]);
    if (t[2] == 0)
        t[2] = 1;
    scale = use_scroll_format_matrix ? JO_FIXED_4 : JO_FIXED_2;
    f = __jo_vdp1_projection_distance;
    cx = JO_MULT_BY_65536(__jo_screen.width_2);
    cy = JO_MULT_BY_65536(__jo_screen.height_2);
    p = &__jo_vdp2_rparams[parameter];
    kt = __jo_vdp2_ktable_offset[parameter];
    jo_vdp2_set_default_rotation_parameter(p, kt);
    if (use_scroll_format_matrix)
    {
        p->matrix[0] = jo_vdp2_rotation_value(jo_fixed_mult(scale, inv[0][0]));
        p->matrix[1] = jo_vdp2_rotation_value(jo_fixed_mult(scale, inv[0][1]));
        p->matrix[2] = jo_vdp2_rotation_value(-jo_fixed_mult(scale, inv[0][2]));
        p->matrix[3] = jo_vdp2_rotation_value(jo_fixed_mult(scale, inv[1][0]));
        p->matrix[4] = jo_vdp2_rotation_value(jo_fixed_mult(scale, inv[1][1]));
        p->matrix[5] = jo_vdp2_rotation_value(-jo_fixed_mult(scale, inv[1][2]));
        p->mx = jo_vdp2_rotation_value(-t[0] - cx);
        p->my = jo_vdp2_rotation_value(-t[1] - cy);
    }
    else
    {
        // The matrix is used as is (screen space): rows of the matrix, translation not rotated
        p->matrix[0] = jo_vdp2_rotation_value(jo_fixed_mult(scale, m[0]));
        p->matrix[1] = jo_vdp2_rotation_value(jo_fixed_mult(scale, m[3]));
        p->matrix[2] = jo_vdp2_rotation_value(-jo_fixed_mult(scale, m[6]));
        p->matrix[3] = jo_vdp2_rotation_value(jo_fixed_mult(scale, m[1]));
        p->matrix[4] = jo_vdp2_rotation_value(jo_fixed_mult(scale, m[4]));
        p->matrix[5] = jo_vdp2_rotation_value(-jo_fixed_mult(scale, m[7]));
        p->mx = jo_vdp2_rotation_value(m[9] - cx);
        p->my = jo_vdp2_rotation_value(m[10] - cy);
    }
#ifdef JO_DEBUG
    for (JO_ZERO(i); i < JO_COUNT_OF(p->matrix); ++i)
        if (JO_ABS((jo_fixed)p->matrix[i]) >= JO_VDP2_ROTATION_MATRIX_LIMIT)
        {
            if (use_scroll_format_matrix)
                jo_core_error("Plane too small for the VDP2: the scale of the matrix must be over 1/2");
            else
                jo_core_error("Plane too big for the VDP2: the scale of the matrix must be under 4");
            return;
        }
#endif
    // Coefficient table address: e = origin + 128 * scale * (row2 . d) / t.z,
    // with d = (h - cx, v - cy, f) for the first pixel (h = 0, v = 0)
    q = (long long)JO_VDP2_KTABLE_SCALE * scale;
    ka = (long long)jo_fixed_mult(inv[2][0], -cx) + jo_fixed_mult(inv[2][1], -cy) + jo_fixed_mult(inv[2][2], f);
    ka = jo_vdp2_div64(((q * ka) >> 16) << 16, t[2]);
    ka += ((long long)((kt >> 2) + JO_VDP2_KTABLE_ORIGIN)) << 16;
    p->kast = ((unsigned int)ka) & JO_VDP2_ROTATION_VALUE_MASK;
    p->dkast = jo_vdp2_rotation_value((jo_fixed)jo_vdp2_div64((((q * inv[2][1]) >> 16)) << (16 + __jo_screen.interlace), t[2]));
    p->dkax = jo_vdp2_rotation_value((jo_fixed)jo_vdp2_div64((((q * inv[2][0]) >> 16)) << (16 + __jo_screen.hires), t[2]));
    jo_vdp2_rparams_changed();
}

/*
██╗   ██╗██████╗ ██╗      █████╗ ███╗   ██╗██╗  ██╗
██║   ██║██╔══██╗██║     ██╔══██╗████╗  ██║██║ ██╔╝
██║   ██║██████╔╝██║     ███████║██╔██╗ ██║█████╔╝
╚██╗ ██╔╝██╔══██╗██║     ██╔══██║██║╚██╗██║██╔═██╗
 ╚████╔╝ ██████╔╝███████╗██║  ██║██║ ╚████║██║  ██╗
  ╚═══╝  ╚═════╝ ╚══════╝╚═╝  ╚═╝╚═╝  ╚═══╝╚═╝  ╚═╝
*/

/** @brief Fields displayed black after a change of the screen mode (the frame buffer of the VDP1 has still the previous
 *  format) */
static volatile int                 __jo_vdp2_hidden_fields = 0;

/** @brief VDP2 VBLANK-IN processing (Internal usage)
 *  @remarks Applies the registers and the rotation parameters
 */
/** @brief Set the latch of the HV counters by the external signal (Internal usage, the light guns: see smpc.c)
 *  @param enabled true: HCNT and VCNT are latched by the light sensor of a gun (TVSTAT.EXLTFG), false: by the reads of EXTEN
 *  @remarks Applied at the next VBLANK
 */
void                                __jo_vdp2_set_external_latch(const bool enabled)
{
    if (((JO_VDP2_GET(JO_VDP2_EXTEN) & JO_VDP2_EXTEN_EXLTEN) != 0) != enabled)
        JO_VDP2_SET_BITS(JO_VDP2_EXTEN, JO_VDP2_EXTEN_EXLTEN, enabled ? JO_VDP2_EXTEN_EXLTEN : 0);
}

/** @brief Display the NBG1 bitmap of jo_vdp2_swap_nbg1_bitmap() with the image of its frame
 *  @remarks Called during VBLANK-IN, after the VDP1 (see __jo_vdp1_displayed_frame_changed())
 */
static void                         jo_vdp2_nbg1_swap_vblank(void)
{
    jo_vdp2_screen                  *s;
    unsigned int                    tag;
    unsigned int                    index;
    unsigned int                    shift;

    if (!__jo_vdp2_nbg1_swapping)
        return;
    if (nbg1_swap_in_frame && (!__jo_vdp1_displayed_frame_changed(&tag) || (int)(tag - nbg1_swap_tag) < 0))
        return;
    nbg1_shown_page ^= 1;
    s = &__jo_vdp2_screens[JO_VDP2_SCREEN_NBG1];
    s->bitmap_addr = jo_vdp2_vram_offset(nbg1_pages[nbg1_shown_page]);
    index = JO_VDP2_REG_INDEX(JO_VDP2_MPOFN);
    shift = JO_MULT_BY_4(JO_VDP2_SCREEN_NBG1);
    __jo_vdp2_shadow[index] = (__jo_vdp2_shadow[index] & ~(JO_VDP2_MAP_OFFSET_MASK << shift)) |
                              (((s->bitmap_addr / JO_VDP2_BANK_SIZE) & JO_VDP2_MAP_OFFSET_MASK) << shift);
    ((volatile unsigned short *)JO_VDP2_REG)[index] = __jo_vdp2_shadow[index];
    nbg1_swap_vblank = jo_core_get_vblank_count();
    __jo_vdp2_nbg1_swapping = false;
}

void                                __jo_vdp2_vblank(void)
{
    if (__jo_vdp2_hidden_fields > 0 && --__jo_vdp2_hidden_fields == 0)
        __jo_vdp2_set_tv_display(true);
    jo_vdp2_commit();
    JO_SHARED(__jo_vdp2_closed_until_vblank) = 0;
    jo_vdp2_rotation_vblank();
    jo_vdp2_frame_vblank();
    jo_vdp2_nbg1_swap_vblank();
}

/*
██╗███╗   ██╗██╗████████╗
██║████╗  ██║██║╚══██╔══╝
██║██╔██╗ ██║██║   ██║
██║██║╚██╗██║██║   ██║
██║██║ ╚████║██║   ██║
╚═╝╚═╝  ╚═══╝╚═╝   ╚═╝
*/

/** @brief Initialize the VDP2: clear the VRAM and the color RAM, set the default registers (Internal usage)
 *  @remarks The display is off after this call
 */
JO_LOW_WORK_RAM_CODE
void                                __jo_vdp2_init_registers(void)
{
    register unsigned int           i;

    // Display off while we initialize the video hardware
    JO_VDP2_TVMD = 0;
    // Clear VRAM and color RAM (by the CPU: the DMA controller took 50 ms instead of 30 ms)
    for (JO_ZERO(i); i < JO_VDP2_VRAM_SIZE; i += 4)
        *(volatile unsigned int *)(JO_VDP2_VRAM + i) = 0;
    for (JO_ZERO(i); i < JO_VDP2_CRAM_SIZE; i += 4)
        *(volatile unsigned int *)(JO_VDP2_CRAM + i) = 0;
    for (JO_ZERO(i); i < JO_VDP2_REG_COUNT; ++i)
        JO_ZERO(__jo_vdp2_shadow[i]);
    for (JO_ZERO(i); i < JO_VDP2_SCREEN_COUNT; ++i)
    {
        jo_memset(&__jo_vdp2_screens[i], 0, sizeof(__jo_vdp2_screens[i]));
        __jo_vdp2_screens[i].pattern = JO_VDP2_PATTERN_1WORD | JO_VDP2_PATTERN_12BIT;
        __jo_vdp2_screens[i].zoom_x = JO_FIXED_1;
        __jo_vdp2_screens[i].zoom_y = JO_FIXED_1;
    }
    JO_ZERO(__jo_vdp2_rotation_map[0]);
    JO_ZERO(__jo_vdp2_rotation_map[1]);
    JO_ZERO(__jo_vdp2_displayed_screens);
    jo_vdp2_mark_all_dirty();
    // Color RAM mode 1 (2048 colors, RGB 555), VRAM banks A and B split.
    // Rotation scroll data banks: A0 = character, A1 = coefficient table, B0 = pattern name
    JO_VDP2_SET(JO_VDP2_RAMCTL, JO_VDP2_RAMCTL_CRAM_MODE_1 | JO_VDP2_RAMCTL_SPLIT_BANK_A | JO_VDP2_RAMCTL_SPLIT_BANK_B |
                                JO_VDP2_RAMCTL_ROTATION_DATA(0, JO_VDP2_ROTATION_DATA_CHARACTER) |
                                JO_VDP2_RAMCTL_ROTATION_DATA(1, JO_VDP2_ROTATION_DATA_COEFFICIENT) |
                                JO_VDP2_RAMCTL_ROTATION_DATA(2, JO_VDP2_ROTATION_DATA_PATTERN_NAME));
    JO_VDP2_SET(JO_VDP2_EXTEN, 0);
    JO_VDP2_SET(JO_VDP2_VRSIZE, 0);
    // Zoom 1:1
    JO_VDP2_SET(JO_VDP2_ZMXIN0, 1);
    JO_VDP2_SET(JO_VDP2_ZMYIN0, 1);
    JO_VDP2_SET(JO_VDP2_ZMXIN1, 1);
    JO_VDP2_SET(JO_VDP2_ZMYIN1, 1);
    // Window 0 and 1 cover the whole screen
    JO_VDP2_SET(JO_VDP2_WPEX0, JO_VDP2_WINDOW_END_X);
    JO_VDP2_SET(JO_VDP2_WPEY0, JO_VDP2_WINDOW_END_Y);
    JO_VDP2_SET(JO_VDP2_WPEX1, JO_VDP2_WINDOW_END_X);
    JO_VDP2_SET(JO_VDP2_WPEY1, JO_VDP2_WINDOW_END_Y);
    // Sprite type 3, mixed palette / RGB sprites
    JO_VDP2_SET(JO_VDP2_SPCTL, JO_VDP2_SPCTL_MIXED_COLOR | __jo_vdp2_sprite_type);
    // Default priorities: NBG0 > sprites > RBG0 > NBG1 > NBG2 > NBG3
    JO_VDP2_SET(JO_VDP2_PRISA, JO_VDP2_PRIORITY_PAIR(5, 6));
    JO_VDP2_SET(JO_VDP2_PRISB, JO_VDP2_PRIORITY_PAIR(5, 5));
    JO_VDP2_SET(JO_VDP2_PRISC, JO_VDP2_PRIORITY_PAIR(5, 5));
    JO_VDP2_SET(JO_VDP2_PRISD, JO_VDP2_PRIORITY_PAIR(5, 5));
    JO_VDP2_SET(JO_VDP2_PRINA, JO_VDP2_PRIORITY_PAIR(3, 7));
    JO_VDP2_SET(JO_VDP2_PRINB, JO_VDP2_PRIORITY_PAIR(1, 2));
    JO_VDP2_SET(JO_VDP2_PRIR, JO_VDP2_PRIORITY_PAIR(0, 4));
    // All screens: 1 word pattern name data, 12 bits character number
    for (JO_ZERO(i); i < JO_VDP2_SCREEN_COUNT; ++i)
        jo_vdp2_update_pattern_register(i);
    // RBG0 256 colors
    __jo_vdp2_screens[JO_VDP2_SCREEN_RBG0].color = JO_VDP2_COLOR_256;
    jo_vdp2_update_character_registers(JO_VDP2_SCREEN_RBG0);
    jo_vdp2_update_cycle_patterns();
    // TV mode (display off)
    jo_vdp2_set_tv_mode();
    JO_VDP2_SET(JO_VDP2_TVMD, __jo_vdp2_tvmd);
    jo_vdp2_flush_now();
}


#ifdef JO_COMPILE_WITH_PRINTF_SUPPORT

/*
████████╗███████╗██╗  ██╗████████╗
╚══██╔══╝██╔════╝╚██╗██╔╝╚══██╔══╝
   ██║   █████╗   ╚███╔╝    ██║
   ██║   ██╔══╝   ██╔██╗    ██║
   ██║   ███████╗██╔╝ ██╗   ██║
   ╚═╝   ╚══════╝╚═╝  ╚═╝   ╚═╝

jo_printf() output on NBG0: 64x64 cells map, 8x8 pixels font, 16 colors cells.
The characters: ASCII (0 to 127) and the half-width katakana of Shift-JIS (0xA1 to 0xDF, one byte each: the comments of
the saves in the backup memory); the other bytes are blank.
Each glyph pixel uses color 1 of the current 16 colors palette (jo_set_printf_color_index()).
The 16 colors palettes 0 to 7 are in the first 256 colors of the color RAM, which is not used by jo_create_palette().
*/

/** @brief Glyph pixel color (in the 16 colors palette) */
# define JO_VDP2_PRINTF_GLYPH_COLOR     (1)
/** @brief Outline pixel color (in the 16 colors palette, see jo_set_printf_outline()) */
# define JO_VDP2_PRINTF_OUTLINE_COLOR   (2)

# define JO_VDP2_PRINTF_MAP             ((volatile unsigned short *)(JO_VDP2_VRAM + JO_VDP2_PRINTF_MAP_OFFSET))
# define JO_VDP2_PRINTF_CHARACTER_BASE  ((JO_VDP2_PRINTF_CELL_OFFSET >> 5) & JO_VDP2_CHARACTER_NUMBER_MASK)

unsigned short                      __jo_vdp2_printf_palette = 0;

/* 8x8 font, ASCII 0 to 127 */
static const unsigned char          __jo_vdp2_printf_font[128 * 8] =
{
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x7E, 0x81, 0xA5, 0x81, 0xBD, 0x99, 0x81, 0x7E,
    0x7E, 0xFF, 0xDB, 0xFF, 0xC3, 0xE7, 0xFF, 0x7E, 0x6C, 0xFE, 0xFE, 0xFE, 0x7C, 0x38, 0x10, 0x00,
    0x10, 0x38, 0x7C, 0xFE, 0x7C, 0x38, 0x10, 0x00, 0x38, 0x7C, 0x38, 0xFE, 0xFE, 0x7C, 0x38, 0x7C,
    0x10, 0x10, 0x38, 0x7C, 0xFE, 0x7C, 0x38, 0x7C, 0x00, 0x00, 0x18, 0x3C, 0x3C, 0x18, 0x00, 0x00,
    0xFF, 0xFF, 0xE7, 0xC3, 0xC3, 0xE7, 0xFF, 0xFF, 0x00, 0x3C, 0x66, 0x42, 0x42, 0x66, 0x3C, 0x00,
    0xFF, 0xC3, 0x99, 0xBD, 0xBD, 0x99, 0xC3, 0xFF, 0x0F, 0x07, 0x0F, 0x7D, 0xCC, 0xCC, 0xCC, 0x78,
    0x3C, 0x66, 0x66, 0x66, 0x3C, 0x18, 0x7E, 0x18, 0x3F, 0x33, 0x3F, 0x30, 0x30, 0x70, 0xF0, 0xE0,
    0x7F, 0x63, 0x7F, 0x63, 0x63, 0x67, 0xE6, 0xC0, 0x99, 0x5A, 0x3C, 0xE7, 0xE7, 0x3C, 0x5A, 0x99,
    0x80, 0xE0, 0xF8, 0xFE, 0xF8, 0xE0, 0x80, 0x00, 0x02, 0x0E, 0x3E, 0xFE, 0x3E, 0x0E, 0x02, 0x00,
    0x18, 0x3C, 0x7E, 0x18, 0x18, 0x7E, 0x3C, 0x18, 0x66, 0x66, 0x66, 0x66, 0x66, 0x00, 0x66, 0x00,
    0x7F, 0xDB, 0xDB, 0x7B, 0x1B, 0x1B, 0x1B, 0x00, 0x3E, 0x63, 0x38, 0x6C, 0x6C, 0x38, 0xCC, 0x78,
    0x00, 0x00, 0x00, 0x00, 0x7E, 0x7E, 0x7E, 0x00, 0x18, 0x3C, 0x7E, 0x18, 0x7E, 0x3C, 0x18, 0xFF,
    0x18, 0x3C, 0x7E, 0x18, 0x18, 0x18, 0x18, 0x00, 0x18, 0x18, 0x18, 0x18, 0x7E, 0x3C, 0x18, 0x00,
    0x00, 0x18, 0x0C, 0xFE, 0x0C, 0x18, 0x00, 0x00, 0x00, 0x30, 0x60, 0xFE, 0x60, 0x30, 0x00, 0x00,
    0x00, 0x00, 0xC0, 0xC0, 0xC0, 0xFE, 0x00, 0x00, 0x00, 0x24, 0x66, 0xFF, 0x66, 0x24, 0x00, 0x00,
    0x00, 0x18, 0x3C, 0x7E, 0xFF, 0xFF, 0x00, 0x00, 0x00, 0xFF, 0xFF, 0x7E, 0x3C, 0x18, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x30, 0x78, 0x78, 0x78, 0x30, 0x00, 0x30, 0x00,
    0x6C, 0x6C, 0x6C, 0x00, 0x00, 0x00, 0x00, 0x00, 0x6C, 0x6C, 0xFE, 0x6C, 0xFE, 0x6C, 0x6C, 0x00,
    0x30, 0x7C, 0xC0, 0x78, 0x0C, 0xF8, 0x30, 0x00, 0x00, 0xC6, 0xCC, 0x18, 0x30, 0x66, 0xC6, 0x00,
    0x38, 0x6C, 0x38, 0x76, 0xDC, 0xCC, 0x76, 0x00, 0x60, 0x60, 0xC0, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x18, 0x30, 0x60, 0x60, 0x60, 0x30, 0x18, 0x00, 0x60, 0x30, 0x18, 0x18, 0x18, 0x30, 0x60, 0x00,
    0x00, 0x66, 0x3C, 0xFF, 0x3C, 0x66, 0x00, 0x00, 0x00, 0x30, 0x30, 0xFC, 0x30, 0x30, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x30, 0x30, 0x60, 0x00, 0x00, 0x00, 0xFC, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x30, 0x30, 0x00, 0x06, 0x0C, 0x18, 0x30, 0x60, 0xC0, 0x80, 0x00,
    0x7C, 0xC6, 0xCE, 0xDE, 0xF6, 0xE6, 0x7C, 0x00, 0x30, 0x70, 0x30, 0x30, 0x30, 0x30, 0xFC, 0x00,
    0x78, 0xCC, 0x0C, 0x38, 0x60, 0xCC, 0xFC, 0x00, 0x78, 0xCC, 0x0C, 0x38, 0x0C, 0xCC, 0x78, 0x00,
    0x1C, 0x3C, 0x6C, 0xCC, 0xFE, 0x0C, 0x1E, 0x00, 0xFC, 0xC0, 0xF8, 0x0C, 0x0C, 0xCC, 0x78, 0x00,
    0x38, 0x60, 0xC0, 0xF8, 0xCC, 0xCC, 0x78, 0x00, 0xFC, 0xCC, 0x0C, 0x18, 0x30, 0x30, 0x30, 0x00,
    0x78, 0xCC, 0xCC, 0x78, 0xCC, 0xCC, 0x78, 0x00, 0x78, 0xCC, 0xCC, 0x7C, 0x0C, 0x18, 0x70, 0x00,
    0x00, 0x30, 0x30, 0x00, 0x00, 0x30, 0x30, 0x00, 0x00, 0x30, 0x30, 0x00, 0x00, 0x30, 0x30, 0x60,
    0x18, 0x30, 0x60, 0xC0, 0x60, 0x30, 0x18, 0x00, 0x00, 0x00, 0xFC, 0x00, 0x00, 0xFC, 0x00, 0x00,
    0x60, 0x30, 0x18, 0x0C, 0x18, 0x30, 0x60, 0x00, 0x78, 0xCC, 0x0C, 0x18, 0x30, 0x00, 0x30, 0x00,
    0x7C, 0xC6, 0xDE, 0xDE, 0xDE, 0xC0, 0x78, 0x00, 0x30, 0x78, 0xCC, 0xCC, 0xFC, 0xCC, 0xCC, 0x00,
    0xFC, 0x66, 0x66, 0x7C, 0x66, 0x66, 0xFC, 0x00, 0x3C, 0x66, 0xC0, 0xC0, 0xC0, 0x66, 0x3C, 0x00,
    0xF8, 0x6C, 0x66, 0x66, 0x66, 0x6C, 0xF8, 0x00, 0x7E, 0x60, 0x60, 0x78, 0x60, 0x60, 0x7E, 0x00,
    0x7E, 0x60, 0x60, 0x78, 0x60, 0x60, 0x60, 0x00, 0x3C, 0x66, 0xC0, 0xC0, 0xCE, 0x66, 0x3E, 0x00,
    0xCC, 0xCC, 0xCC, 0xFC, 0xCC, 0xCC, 0xCC, 0x00, 0x78, 0x30, 0x30, 0x30, 0x30, 0x30, 0x78, 0x00,
    0x1E, 0x0C, 0x0C, 0x0C, 0xCC, 0xCC, 0x78, 0x00, 0xE6, 0x66, 0x6C, 0x78, 0x6C, 0x66, 0xE6, 0x00,
    0x60, 0x60, 0x60, 0x60, 0x60, 0x60, 0x7E, 0x00, 0xC6, 0xEE, 0xFE, 0xFE, 0xD6, 0xC6, 0xC6, 0x00,
    0xC6, 0xE6, 0xF6, 0xDE, 0xCE, 0xC6, 0xC6, 0x00, 0x38, 0x6C, 0xC6, 0xC6, 0xC6, 0x6C, 0x38, 0x00,
    0xFC, 0x66, 0x66, 0x7C, 0x60, 0x60, 0xF0, 0x00, 0x78, 0xCC, 0xCC, 0xCC, 0xDC, 0x78, 0x1C, 0x00,
    0xFC, 0x66, 0x66, 0x7C, 0x6C, 0x66, 0xE6, 0x00, 0x78, 0xCC, 0xE0, 0x70, 0x1C, 0xCC, 0x78, 0x00,
    0xFC, 0x30, 0x30, 0x30, 0x30, 0x30, 0x30, 0x00, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xFC, 0x00,
    0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0x78, 0x30, 0x00, 0xC6, 0xC6, 0xC6, 0xD6, 0xFE, 0xEE, 0xC6, 0x00,
    0xC6, 0xC6, 0x6C, 0x38, 0x38, 0x6C, 0xC6, 0x00, 0xCC, 0xCC, 0xCC, 0x78, 0x30, 0x30, 0x78, 0x00,
    0xFE, 0x06, 0x0C, 0x18, 0x30, 0x60, 0xFE, 0x00, 0x78, 0x60, 0x60, 0x60, 0x60, 0x60, 0x78, 0x00,
    0xC0, 0x60, 0x30, 0x18, 0x0C, 0x06, 0x02, 0x00, 0x78, 0x18, 0x18, 0x18, 0x18, 0x18, 0x78, 0x00,
    0x10, 0x38, 0x6C, 0xC6, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xFF,
    0x30, 0x30, 0x18, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x78, 0x0C, 0x7C, 0xCC, 0x76, 0x00,
    0xE0, 0x60, 0x60, 0x7C, 0x66, 0x66, 0xDC, 0x00, 0x00, 0x00, 0x78, 0xCC, 0xC0, 0xCC, 0x78, 0x00,
    0x1C, 0x0C, 0x0C, 0x7C, 0xCC, 0xCC, 0x76, 0x00, 0x00, 0x00, 0x78, 0xCC, 0xFC, 0xC0, 0x78, 0x00,
    0x38, 0x6C, 0x60, 0xF0, 0x60, 0x60, 0xF0, 0x00, 0x00, 0x00, 0x76, 0xCC, 0xCC, 0x7C, 0x0C, 0xF8,
    0xE0, 0x60, 0x6C, 0x76, 0x66, 0x66, 0xE6, 0x00, 0x30, 0x00, 0x70, 0x30, 0x30, 0x30, 0x78, 0x00,
    0x0C, 0x00, 0x0C, 0x0C, 0x0C, 0xCC, 0xCC, 0x78, 0xE0, 0x60, 0x66, 0x6C, 0x78, 0x6C, 0xE6, 0x00,
    0x70, 0x30, 0x30, 0x30, 0x30, 0x30, 0x78, 0x00, 0x00, 0x00, 0xCC, 0xFE, 0xFE, 0xD6, 0xC6, 0x00,
    0x00, 0x00, 0xF8, 0xCC, 0xCC, 0xCC, 0xCC, 0x00, 0x00, 0x00, 0x78, 0xCC, 0xCC, 0xCC, 0x78, 0x00,
    0x00, 0x00, 0xDC, 0x66, 0x66, 0x7C, 0x60, 0xF0, 0x00, 0x00, 0x76, 0xCC, 0xCC, 0x7C, 0x0C, 0x1E,
    0x00, 0x00, 0xDC, 0x76, 0x66, 0x60, 0xF0, 0x00, 0x00, 0x00, 0x7C, 0xC0, 0x78, 0x0C, 0xF8, 0x00,
    0x10, 0x30, 0x7C, 0x30, 0x30, 0x34, 0x18, 0x00, 0x00, 0x00, 0xCC, 0xCC, 0xCC, 0xCC, 0x76, 0x00,
    0x00, 0x00, 0xCC, 0xCC, 0xCC, 0x78, 0x30, 0x00, 0x00, 0x00, 0xC6, 0xD6, 0xFE, 0xFE, 0x6C, 0x00,
    0x00, 0x00, 0xC6, 0x6C, 0x38, 0x6C, 0xC6, 0x00, 0x00, 0x00, 0xCC, 0xCC, 0xCC, 0x7C, 0x0C, 0xF8,
    0x00, 0x00, 0xFC, 0x98, 0x30, 0x64, 0xFC, 0x00, 0x1C, 0x30, 0x30, 0xE0, 0x30, 0x30, 0x1C, 0x00,
    0x18, 0x18, 0x18, 0x00, 0x18, 0x18, 0x18, 0x00, 0xE0, 0x30, 0x30, 0x1C, 0x30, 0x30, 0xE0, 0x00,
    0x76, 0xDC, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10, 0x38, 0x6C, 0xC6, 0xC6, 0xFE, 0x00

};

/** @brief The color of a pixel of a printf character (0: transparent, the glyph color, the outline color)
 *  @param c Character
 *  @param x Column (0: left)
 *  @param y Row (0: top)
 *  @param outline The pixels around the glyph in the outline color (inside the 8x8 cell)
 */
/* 8x8 font, the half-width katakana of JIS X 0201: Shift-JIS 0xA1 to 0xDF (the comments of the saves in the backup
   memory, see jo_backup_get_file_info()) */
static const unsigned char          __jo_vdp2_printf_kana_font[(0xDF - 0xA1 + 1) * 8] =
{
    0x00, 0x00, 0x00, 0x00, 0x70, 0xD8, 0x70, 0x00, // 0xA1 ideographic full stop
    0x7C, 0x60, 0x60, 0x60, 0x60, 0x00, 0x00, 0x00, // 0xA2 left corner bracket
    0x00, 0x00, 0x0C, 0x0C, 0x0C, 0x0C, 0x7C, 0x00, // 0xA3 right corner bracket
    0x00, 0x00, 0x00, 0x00, 0x60, 0x30, 0x18, 0x00, // 0xA4 ideographic comma
    0x00, 0x00, 0x00, 0x30, 0x30, 0x00, 0x00, 0x00, // 0xA5 katakana middle dot
    0xFC, 0x0C, 0xFC, 0x0C, 0x18, 0x30, 0x60, 0x00, // 0xA6 katakana letter wo
    0x00, 0x00, 0xFC, 0x18, 0x38, 0x30, 0x60, 0x00, // 0xA7 katakana letter small a
    0x00, 0x00, 0x0C, 0x18, 0x78, 0xD8, 0x18, 0x00, // 0xA8 katakana letter small i
    0x00, 0x00, 0x30, 0xFC, 0xCC, 0x18, 0x60, 0x00, // 0xA9 katakana letter small u
    0x00, 0x00, 0x00, 0xF8, 0x30, 0x30, 0xFC, 0x00, // 0xAA katakana letter small e
    0x00, 0x00, 0x18, 0xFC, 0x38, 0x78, 0xD8, 0x00, // 0xAB katakana letter small o
    0x00, 0x00, 0x60, 0xFC, 0x6C, 0x30, 0x30, 0x00, // 0xAC katakana letter small ya
    0x00, 0x00, 0x00, 0x78, 0x18, 0x18, 0xFC, 0x00, // 0xAD katakana letter small yu
    0x00, 0x00, 0xF8, 0x18, 0xF8, 0x18, 0xF8, 0x00, // 0xAE katakana letter small yo
    0x00, 0x00, 0x00, 0xAC, 0xAC, 0x18, 0x70, 0x00, // 0xAF katakana letter small tu
    0x00, 0x00, 0x00, 0xFC, 0x00, 0x00, 0x00, 0x00, // 0xB0 katakana-hiragana prolonged sound mark
    0xFC, 0x0C, 0x38, 0x30, 0x30, 0x60, 0xC0, 0x00, // 0xB1 katakana letter a
    0x0C, 0x18, 0x38, 0x78, 0xD8, 0x18, 0x18, 0x00, // 0xB2 katakana letter i
    0x30, 0x30, 0xFC, 0xCC, 0x0C, 0x18, 0x60, 0x00, // 0xB3 katakana letter u
    0x00, 0xFC, 0x30, 0x30, 0x30, 0x30, 0xFC, 0x00, // 0xB4 katakana letter e
    0x18, 0x18, 0xFC, 0x38, 0x78, 0xD8, 0x18, 0x00, // 0xB5 katakana letter o
    0x30, 0x30, 0xFC, 0x66, 0x66, 0x66, 0xCC, 0x00, // 0xB6 katakana letter ka
    0x60, 0xFC, 0x60, 0xFC, 0x30, 0x30, 0x30, 0x00, // 0xB7 katakana letter ki
    0x60, 0x7C, 0xCC, 0x0C, 0x18, 0x30, 0xC0, 0x00, // 0xB8 katakana letter ku
    0x60, 0x7C, 0xD8, 0x98, 0x18, 0x30, 0x60, 0x00, // 0xB9 katakana letter ke
    0x00, 0xFC, 0x0C, 0x0C, 0x0C, 0x0C, 0xFC, 0x00, // 0xBA katakana letter ko
    0x6C, 0x6C, 0xFC, 0x6C, 0x0C, 0x18, 0x60, 0x00, // 0xBB katakana letter sa
    0xC0, 0x20, 0xC6, 0x06, 0x0C, 0x30, 0xE0, 0x00, // 0xBC katakana letter si
    0xFC, 0x0C, 0x0C, 0x18, 0x3C, 0x66, 0xC0, 0x00, // 0xBD katakana letter su
    0x60, 0x60, 0xFC, 0x6C, 0x78, 0x60, 0x3C, 0x00, // 0xBE katakana letter se
    0xC6, 0x66, 0x0C, 0x0C, 0x18, 0x30, 0xE0, 0x00, // 0xBF katakana letter so
    0x60, 0x7C, 0xCC, 0x78, 0x18, 0x30, 0xC0, 0x00, // 0xC0 katakana letter ta
    0x1C, 0xF0, 0x30, 0xFC, 0x30, 0x30, 0x60, 0x00, // 0xC1 katakana letter ti
    0x00, 0xA6, 0xA6, 0x0C, 0x18, 0x30, 0xE0, 0x00, // 0xC2 katakana letter tu
    0x78, 0x00, 0xFC, 0x30, 0x30, 0x60, 0xC0, 0x00, // 0xC3 katakana letter te
    0x60, 0x60, 0x60, 0x78, 0x6C, 0x60, 0x60, 0x00, // 0xC4 katakana letter to
    0x30, 0x30, 0xFC, 0x30, 0x30, 0x60, 0xC0, 0x00, // 0xC5 katakana letter na
    0x00, 0x78, 0x00, 0x00, 0x00, 0xFC, 0x00, 0x00, // 0xC6 katakana letter ni
    0xFC, 0x0C, 0x38, 0x18, 0x78, 0xCC, 0x00, 0x00, // 0xC7 katakana letter nu
    0x30, 0xFC, 0x18, 0x38, 0x7C, 0xD8, 0x18, 0x00, // 0xC8 katakana letter ne
    0x0C, 0x0C, 0x18, 0x18, 0x30, 0x60, 0xC0, 0x00, // 0xC9 katakana letter no
    0x00, 0x28, 0x6C, 0x66, 0xC6, 0x86, 0x00, 0x00, // 0xCA katakana letter ha
    0xC0, 0xCC, 0xF0, 0xC0, 0xC0, 0xC0, 0x7C, 0x00, // 0xCB katakana letter hi
    0xFC, 0x0C, 0x0C, 0x0C, 0x18, 0x30, 0xC0, 0x00, // 0xCC katakana letter hu
    0x00, 0x00, 0x30, 0x6C, 0xC6, 0x02, 0x00, 0x00, // 0xCD katakana letter he
    0x30, 0xFC, 0x30, 0xB4, 0xB4, 0x30, 0x70, 0x00, // 0xCE katakana letter ho
    0xFC, 0x0C, 0x18, 0x30, 0x30, 0x18, 0x18, 0x00, // 0xCF katakana letter ma
    0x78, 0x0C, 0x78, 0x0C, 0x00, 0x78, 0x0C, 0x00, // 0xD0 katakana letter mi
    0x18, 0x18, 0x30, 0x30, 0x64, 0x6C, 0xFC, 0x00, // 0xD1 katakana letter mu
    0x0C, 0x0C, 0xD8, 0x70, 0x38, 0x6C, 0xC0, 0x00, // 0xD2 katakana letter me
    0xFC, 0x30, 0xFC, 0x30, 0x30, 0x30, 0x1C, 0x00, // 0xD3 katakana letter mo
    0x60, 0x60, 0xFC, 0x6C, 0x30, 0x30, 0x30, 0x00, // 0xD4 katakana letter ya
    0x00, 0x78, 0x18, 0x18, 0x18, 0x18, 0xFC, 0x00, // 0xD5 katakana letter yu
    0xFC, 0x0C, 0x0C, 0xFC, 0x0C, 0x0C, 0xFC, 0x00, // 0xD6 katakana letter yo
    0x78, 0x00, 0xFC, 0x0C, 0x0C, 0x18, 0x60, 0x00, // 0xD7 katakana letter ra
    0xCC, 0xCC, 0xCC, 0xCC, 0x0C, 0x18, 0x60, 0x00, // 0xD8 katakana letter ri
    0x6C, 0x6C, 0x6C, 0x6C, 0x6C, 0x6C, 0xCC, 0x00, // 0xD9 katakana letter ru
    0xC0, 0xC0, 0xC0, 0xC0, 0xCC, 0xD8, 0xF0, 0x00, // 0xDA katakana letter re
    0x00, 0xFC, 0xCC, 0xCC, 0xCC, 0xFC, 0x00, 0x00, // 0xDB katakana letter ro
    0xFC, 0xCC, 0xCC, 0x0C, 0x0C, 0x18, 0x60, 0x00, // 0xDC katakana letter wa
    0xC0, 0x60, 0x02, 0x06, 0x0C, 0x18, 0xF0, 0x00, // 0xDD katakana letter n
    0x28, 0x50, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, // 0xDE katakana voiced sound mark
    0x60, 0x90, 0x60, 0x00, 0x00, 0x00, 0x00, 0x00, // 0xDF katakana semi-voiced sound mark
};

/** @brief 4 bits spread to 4 pixels of 4 bits (the pixel 1 for a bit set, bit 3 in the left pixel) */
static const unsigned short         __jo_vdp2_printf_spread[16] =
{
    0x0000, 0x0001, 0x0010, 0x0011, 0x0100, 0x0101, 0x0110, 0x0111,
    0x1000, 0x1001, 0x1010, 0x1011, 0x1100, 0x1101, 0x1110, 0x1111,
};

/** @brief 8 bits spread to 8 pixels of 4 bits (the pixel 1 for a bit set, bit 7 in the left pixel, in the high bits)
 *  @param bits Bits (0 to 255)
 */
static __jo_force_inline unsigned int jo_vdp2_printf_spread(const unsigned int bits)
{
    return (((unsigned int)__jo_vdp2_printf_spread[bits >> 4] << 16) | __jo_vdp2_printf_spread[bits & 15]);
}

/** @brief A row of a printf character: its 8 pixels of 4 bits (0: transparent, the glyph color, the outline color), the left
 *  pixel in the high bits
 *  @param c Character
 *  @param y Row (0: top)
 *  @param outline The pixels around the glyph (the 8 pixels around each pixel of the glyph, inside the 8x8 cell) in the
 *  outline color
 */
static unsigned int                 jo_vdp2_printf_row(const unsigned int c, const int y, const bool outline)
{
    const unsigned char             *glyph;
    unsigned int                    bits;
    unsigned int                    around;

    if (c < 128)
        glyph = &__jo_vdp2_printf_font[JO_MULT_BY_8(c)];
    else if (c >= 0xA1 && c <= 0xDF)
        glyph = &__jo_vdp2_printf_kana_font[JO_MULT_BY_8(c - 0xA1)];
    else
        return (0);
    bits = glyph[y];
    JO_ZERO(around);
    if (outline)
    {
        around = bits | (y > 0 ? glyph[y - 1] : 0) | (y < 7 ? glyph[y + 1] : 0);
        around = (around | (around << 1) | (around >> 1)) & ~bits & 0xFF;
    }
    // (each bit spread to a pixel of 4 bits by a table; the glyph and the outline don't share a pixel)
    return (jo_vdp2_printf_spread(bits) * JO_VDP2_PRINTF_GLYPH_COLOR + jo_vdp2_printf_spread(around) * JO_VDP2_PRINTF_OUTLINE_COLOR);
}

/** @brief The text drawn with the outline (see jo_set_printf_outline()): the font written again by jo_tate_set() */
static bool                         __jo_vdp2_printf_outline = false;

#ifdef JO_COMPILE_WITH_TATE_SUPPORT

/** @brief Pixels of a side of a character of the text */
# define JO_VDP2_PRINTF_GLYPH_SIZE      (8)
/** @brief Bits of a pixel of the text (16 colors) */
# define JO_VDP2_PRINTF_PIXEL_BITS      (4)
# define JO_VDP2_PRINTF_PIXEL_MASK      (0xF)

/** @brief A pixel of a row of a character (see jo_vdp2_printf_row()) */
static  __jo_force_inline unsigned int jo_vdp2_printf_pixel(const unsigned int row, const int x)
{
    return ((row >> ((JO_VDP2_PRINTF_GLYPH_SIZE - 1 - x) * JO_VDP2_PRINTF_PIXEL_BITS)) & JO_VDP2_PRINTF_PIXEL_MASK);
}

/** @brief A row of a character turned for the vertical screen (see jo_tate_set())
 *  @param rows The rows of the character (see jo_vdp2_printf_row())
 *  @param y Row of the character turned
 */
static unsigned int                 jo_vdp2_tate_glyph_row(const unsigned int * const rows, const int y)
{
    unsigned int                    out;
    register int                    x;

    JO_ZERO(out);
    for (JO_ZERO(x); x < JO_VDP2_PRINTF_GLYPH_SIZE; ++x)
    {
        out <<= JO_VDP2_PRINTF_PIXEL_BITS;
        // (turned to the left: the pixel (x, y) shows the pixel (y, 7 - x) of the character; to the right: (7 - y, x))
        if (__jo_tate == JO_TATE_LEFT)
            out |= jo_vdp2_printf_pixel(rows[JO_VDP2_PRINTF_GLYPH_SIZE - 1 - x], y);
        else
            out |= jo_vdp2_printf_pixel(rows[x], JO_VDP2_PRINTF_GLYPH_SIZE - 1 - y);
    }
    return (out);
}

/** @brief The cell of the map of the text for a column and a line of the text as the player sees it (see jo_tate_set())
 *  @param x Column (the text continues on the next line after the 64 columns of the map)
 *  @param y Line
 */
static unsigned int                 jo_vdp2_tate_text_offset(const int x, const int y)
{
    const int                       column = x & 63;
    const int                       line = (y + (x >> 6)) & 63;

    if (__jo_tate == JO_TATE_LEFT)
        return (JO_MULT_BY_64(column) + ((JO_DIV_BY_8(__jo_screen.background_width) - 1 - line) & 63));
    return (JO_MULT_BY_64((JO_DIV_BY_8(__jo_screen.background_height) - 1 - column) & 63) + line);
}

#endif

/** @brief Write the characters of the printf font in VRAM
 *  @param outline With the outline (see jo_set_printf_outline())
 *  @remarks A row of a character per write (2.4 ms at the start of each program, 4.8 ms with the outline)
 */
static void                         jo_vdp2_write_printf_font(const bool outline)
{
    volatile unsigned int           *cell;
    register unsigned int           c;
    register int                    y;
#ifdef JO_COMPILE_WITH_TATE_SUPPORT
    unsigned int                    rows[JO_VDP2_PRINTF_GLYPH_SIZE];
#endif

    __jo_vdp2_printf_outline = outline;
    // Characters: 256 cells of 8x8 pixels at 4 bits per pixel (2 pixels per byte, left pixel in the high nibble)
    cell = (volatile unsigned int *)(JO_VDP2_VRAM + JO_VDP2_PRINTF_CELL_OFFSET);
    for (JO_ZERO(c); c < 256; ++c)
    {
#ifdef JO_COMPILE_WITH_TATE_SUPPORT
        if (__jo_tate != JO_TATE_OFF)
        {
            for (JO_ZERO(y); y < JO_VDP2_PRINTF_GLYPH_SIZE; ++y)
                rows[y] = jo_vdp2_printf_row(c, y, outline);
            for (JO_ZERO(y); y < JO_VDP2_PRINTF_GLYPH_SIZE; ++y)
                *cell++ = jo_vdp2_tate_glyph_row(rows, y);
            continue;
        }
#endif
        for (JO_ZERO(y); y < 8; ++y)
            *cell++ = jo_vdp2_printf_row(c, y, outline);
    }
}

void                                jo_set_printf_outline(const bool enabled, const jo_color color)
{
    register int                    k;

    // (the outline color in the 8 palettes of the printf: the color 2 of each one)
    for (JO_ZERO(k); k < 8; ++k)
        jo_set_palette_register((unsigned short)(JO_VDP2_PRINTF_OUTLINE_COLOR + JO_MULT_BY_16(k)), color);
    jo_vdp2_write_printf_font(enabled);
}

/** @brief Load the printf font and set NBG0 for jo_printf() */
JO_LOW_WORK_RAM_CODE
static void                         jo_vdp2_init_printf_font(void)
{
    register unsigned int           c;

    jo_vdp2_write_printf_font(false);
    // Map filled with spaces (a 16 colors cell is 32 bytes: 1 character number)
    for (JO_ZERO(c); c < 64 * 64; ++c)
        JO_VDP2_PRINTF_MAP[c] = JO_VDP2_PRINTF_CHARACTER_BASE + ' ';
    JO_ZERO(__jo_vdp2_printf_palette);
    jo_vdp2_set_character_mode(JO_VDP2_SCREEN_NBG0, JO_VDP2_COLOR_16, 0);
    jo_vdp2_set_plane_size(JO_VDP2_SCREEN_NBG0, 0);
    jo_vdp2_set_cell(JO_VDP2_SCREEN_NBG0, (void *)(JO_VDP2_VRAM + JO_VDP2_PRINTF_CELL_OFFSET), JO_VDP2_PATTERN_1WORD | JO_VDP2_PATTERN_12BIT);
    jo_vdp2_set_map(JO_VDP2_SCREEN_NBG0, (void *)(JO_VDP2_VRAM + JO_VDP2_PRINTF_MAP_OFFSET));
}

/** @brief The VRAM of the text is used by the game (jo_vdp2_free_printf()) */
static bool                         __jo_vdp2_printf_freed = false;

/** @brief Cells of the map of the text (64 x 64) */
# define JO_VDP2_PRINTF_MAP_CELLS       (64 * 64)

/** @brief Write the cells of the text waiting for their image (see __jo_vdp2_frame_cells)
 *  @param end Until this counter (the cells already written before it: nothing)
 *  @remarks Called during VBLANK-IN, or with the interrupts masked
 */
static void                         jo_vdp2_apply_text(const unsigned int end)
{
    const jo_vdp2_frame_cell        *cell;
    volatile unsigned short         *map;
    unsigned short                  value;
    int                             count;

    while ((int)(end - __jo_vdp2_cells_tail) > 0)
    {
        cell = &__jo_vdp2_frame_cells[__jo_vdp2_cells_tail++ & (JO_VDP2_FRAME_CELLS - 1)];
        if (!(cell->offset & JO_VDP2_FRAME_CELL_RUN))
        {
            JO_VDP2_PRINTF_MAP[cell->offset] = cell->value;
            continue;
        }
        map = JO_VDP2_PRINTF_MAP + (cell->offset & ~JO_VDP2_FRAME_CELL_RUN);
        value = cell->value;
        count = __jo_vdp2_frame_cells[__jo_vdp2_cells_tail++ & (JO_VDP2_FRAME_CELLS - 1)].offset;
        for (; count > 0; --count)
            *map++ = value;
    }
}

/** @brief Room for cells of text with the image of the frame
 *  @param count Cells (entries of the ring)
 *  @param sr Status register of the caller (before its interrupts were masked)
 *  @return true: in the ring; false: written at once (out of a frame, the ring full), after the cells still waiting (they
 *  would cover the new ones with their image)
 */
static bool                         jo_vdp2_text_room(const unsigned int count, const unsigned int sr)
{
    if (__jo_vdp2_frame_cells != JO_NULL && !__jo_vdp2_now && jo_vdp2_in_frame(sr) &&
        __jo_vdp2_cells_head - __jo_vdp2_cells_tail + count <= JO_VDP2_FRAME_CELLS)
        return (true);
    if (__jo_vdp2_frame_cells != JO_NULL)
        jo_vdp2_apply_text(__jo_vdp2_cells_head);
    return (false);
}

/** @brief The ring of the text allocated at the first text of a frame (see __jo_vdp2_frame_cells) */
static  __jo_force_inline void      jo_vdp2_text_ring(void)
{
    if (__jo_vdp2_frame_cells == JO_NULL && __jo_core_frame_open)
        __jo_vdp2_frame_cells = (jo_vdp2_frame_cell *)jo_malloc(JO_VDP2_FRAME_CELLS * sizeof(*__jo_vdp2_frame_cells));
}

/** @brief The cell of the map of a character of a text
 *  @param x Column of the text
 *  @param y Line of the text
 *  @param offset Cell of the text (its first character)
 *  @param i Character
 */
static  __jo_force_inline unsigned int jo_vdp2_text_cell(const int x, const int y, const unsigned int offset, const unsigned int i)
{
#ifdef JO_COMPILE_WITH_TATE_SUPPORT
    if (__jo_tate != JO_TATE_OFF)
        return (jo_vdp2_tate_text_offset(x + (int)i, y));
#else
    JO_UNUSED_ARG(x);
    JO_UNUSED_ARG(y);
#endif
    return (offset + i);
}

/** @brief Print a string on NBG0 (Internal usage)
 *  @param x Horizontal position (cells)
 *  @param y Vertical position (cells)
 *  @param str String
 *  @remarks The text continues on the next line at the end of the line. In a frame of jo_core_run(): written with the
 *  image of the frame (see __jo_vdp2_frame_cells)
 */
void                                __jo_vdp2_print(const int x, const int y, const char * str)
{
    jo_vdp2_frame_cell              *cell;
    unsigned int                    offset;
    unsigned int                    length;
    unsigned int                    sr;
    unsigned int                    i;

    // (the frame buffer takes the VRAM of the text: nothing written there)
    if (__jo_vdp2_framebuffer_on || __jo_vdp2_printf_freed)
        return;
    offset = JO_MULT_BY_64(y & 63) + (x & 63);
    for (JO_ZERO(length); str[length] && offset + length < JO_VDP2_PRINTF_MAP_CELLS; ++length)
        ;
    jo_vdp2_text_ring();
    sr = __jo_core_disable_interrupts();
    if (!jo_vdp2_text_room(length, sr))
    {
        for (JO_ZERO(i); i < length; ++i)
            JO_VDP2_PRINTF_MAP[jo_vdp2_text_cell(x, y, offset, i)] =
                __jo_vdp2_printf_palette | (JO_VDP2_PRINTF_CHARACTER_BASE + (unsigned char)str[i]);
        __jo_core_restore_interrupts(sr);
        return;
    }
    for (JO_ZERO(i); i < length; ++i)
    {
        cell = &__jo_vdp2_frame_cells[(__jo_vdp2_cells_head + i) & (JO_VDP2_FRAME_CELLS - 1)];
        cell->packed = (jo_vdp2_text_cell(x, y, offset, i) << 16) |
            (__jo_vdp2_printf_palette | (JO_VDP2_PRINTF_CHARACTER_BASE + (unsigned char)str[i]));
    }
    __jo_vdp2_cells_head += length;
    __jo_vdp2_frame_text = true;
    __jo_core_restore_interrupts(sr);
}

/** @brief Clear cells of the text of NBG0 (Internal usage, see jo_clear_screen_line())
 *  @param x Horizontal position (cells)
 *  @param y Vertical position (cells)
 *  @param count Cells
 *  @remarks In a frame of jo_core_run(): with the image of the frame, one run in the ring (see __jo_vdp2_frame_cells)
 */
void                                __jo_vdp2_clear_text(const int x, const int y, const int count)
{
    jo_vdp2_frame_cell              *cell;
    unsigned short                  value;
    unsigned int                    offset;
    unsigned int                    length;
    unsigned int                    sr;
    unsigned int                    i;

    if (__jo_vdp2_framebuffer_on || __jo_vdp2_printf_freed)
        return;

    offset = JO_MULT_BY_64(y & 63) + (x & 63);
    length = (unsigned int)JO_CLAMP(count, 0, (int)(JO_VDP2_PRINTF_MAP_CELLS - offset));
    value = __jo_vdp2_printf_palette | (JO_VDP2_PRINTF_CHARACTER_BASE + ' ');
#ifdef JO_COMPILE_WITH_TATE_SUPPORT
    // (the cells of a line of the vertical screen are a column of the map: one by one, as many as the screen shows)
    if (__jo_tate != JO_TATE_OFF)
    {
        length = (unsigned int)JO_CLAMP(count, 0, JO_DIV_BY_8(__jo_screen.background_height) - x);
        jo_vdp2_text_ring();
        sr = __jo_core_disable_interrupts();
        if (!jo_vdp2_text_room(length, sr))
        {
            for (JO_ZERO(i); i < length; ++i)
                JO_VDP2_PRINTF_MAP[jo_vdp2_tate_text_offset(x + (int)i, y)] = value;
            __jo_core_restore_interrupts(sr);
            return;
        }
        for (JO_ZERO(i); i < length; ++i)
            __jo_vdp2_frame_cells[__jo_vdp2_cells_head++ & (JO_VDP2_FRAME_CELLS - 1)].packed =
                (jo_vdp2_tate_text_offset(x + (int)i, y) << 16) | value;
        __jo_vdp2_frame_text = true;
        __jo_core_restore_interrupts(sr);
        return;
    }
#endif
    jo_vdp2_text_ring();
    sr = __jo_core_disable_interrupts();
    if (!jo_vdp2_text_room(2, sr))
    {
        for (JO_ZERO(i); i < length; ++i)
            JO_VDP2_PRINTF_MAP[offset + i] = value;
        __jo_core_restore_interrupts(sr);
        return;
    }
    cell = &__jo_vdp2_frame_cells[__jo_vdp2_cells_head++ & (JO_VDP2_FRAME_CELLS - 1)];
    cell->offset = (unsigned short)(offset | JO_VDP2_FRAME_CELL_RUN);
    cell->value = value;
    __jo_vdp2_frame_cells[__jo_vdp2_cells_head++ & (JO_VDP2_FRAME_CELLS - 1)].offset = (unsigned short)length;
    __jo_vdp2_frame_text = true;
    __jo_core_restore_interrupts(sr);
}

#endif // JO_COMPILE_WITH_PRINTF_SUPPORT

#ifdef JO_COMPILE_WITH_TATE_SUPPORT

jo_tate_mode                        __jo_tate = JO_TATE_OFF;

void                                jo_tate_set(const jo_tate_mode mode)
{
#ifdef JO_COMPILE_WITH_PRINTF_SUPPORT
    unsigned int                    sr;
    register unsigned int           c;
#endif

    if (mode == __jo_tate)
        return;
    __jo_tate = mode;
#ifdef JO_COMPILE_WITH_PRINTF_SUPPORT
    if (__jo_vdp2_framebuffer_on || __jo_vdp2_printf_freed)
        return;
    jo_vdp2_write_printf_font(__jo_vdp2_printf_outline);
    // (the text waiting for its image written first: then the whole map cleared)
    sr = __jo_core_disable_interrupts();
    if (__jo_vdp2_frame_cells != JO_NULL)
        jo_vdp2_apply_text(__jo_vdp2_cells_head);
    for (JO_ZERO(c); c < JO_VDP2_PRINTF_MAP_CELLS; ++c)
        JO_VDP2_PRINTF_MAP[c] = __jo_vdp2_printf_palette | (JO_VDP2_PRINTF_CHARACTER_BASE + ' ');
    __jo_core_restore_interrupts(sr);
#endif
}

#endif


void                                jo_set_default_background_color(const jo_color background_color)
{
    if (back_color == JO_NULL)
        back_color = jo_vdp2_malloc_autosize(JO_VDP2_RAM_BACK_COLOR);
    back_color_value = background_color;
    jo_vdp2_set_back_color(back_color, background_color);
}

void                                jo_vdp2_set_border_uses_background_color(const bool enabled)
{
    __jo_vdp2_border_back_color = enabled;
    if (enabled)
        __jo_vdp2_tvmd |= JO_VDP2_TVMD_BORDER_BACK_COLOR;
    else
        __jo_vdp2_tvmd &= ~JO_VDP2_TVMD_BORDER_BACK_COLOR;
    JO_VDP2_SET(JO_VDP2_TVMD, __jo_vdp2_tvmd | (JO_VDP2_GET(JO_VDP2_TVMD) & JO_VDP2_TVMD_DISPLAY));
}

/** @brief The weight of the second color in jo_color_mix() for the whole of it */
#define JO_COLOR_MIX_ONE                    (256)
/** @brief Fraction bits of the weight of jo_color_mix() stepped along a gradient */
#define JO_GRADIENT_FRACTION_BITS           (16)

/** @brief Steps of a sector of the color wheel (from a color to the next, see JO_COLOR_HUE_TURN) */
#define JO_COLOR_HUE_SECTOR                 (256)
#define JO_COLOR_HUE_FULL                   (255)

/** @brief The sectors of the color wheel */
typedef enum
{
    JO_COLOR_HUE_RED_TO_YELLOW = 0,
    JO_COLOR_HUE_YELLOW_TO_GREEN,
    JO_COLOR_HUE_GREEN_TO_CYAN,
    JO_COLOR_HUE_CYAN_TO_BLUE,
    JO_COLOR_HUE_BLUE_TO_MAGENTA,
    JO_COLOR_HUE_MAGENTA_TO_RED
}                                   jo_color_hue_sector;

void                                jo_color_hue_rgb(const int hue, unsigned char * const r, unsigned char * const g, unsigned char * const b)
{
    int                             wrapped;
    int                             sector;
    int                             up;
    int                             down;

    wrapped = hue % JO_COLOR_HUE_TURN;
    if (wrapped < 0)
        wrapped += JO_COLOR_HUE_TURN;
    sector = wrapped / JO_COLOR_HUE_SECTOR;
    up = wrapped % JO_COLOR_HUE_SECTOR;
    down = JO_COLOR_HUE_FULL - up;
    *r = (unsigned char)(sector == JO_COLOR_HUE_RED_TO_YELLOW || sector == JO_COLOR_HUE_MAGENTA_TO_RED ? JO_COLOR_HUE_FULL :
                         sector == JO_COLOR_HUE_YELLOW_TO_GREEN ? down : sector == JO_COLOR_HUE_BLUE_TO_MAGENTA ? up : 0);
    *g = (unsigned char)(sector == JO_COLOR_HUE_YELLOW_TO_GREEN || sector == JO_COLOR_HUE_GREEN_TO_CYAN ? JO_COLOR_HUE_FULL :
                         sector == JO_COLOR_HUE_RED_TO_YELLOW ? up : sector == JO_COLOR_HUE_CYAN_TO_BLUE ? down : 0);
    *b = (unsigned char)(sector == JO_COLOR_HUE_CYAN_TO_BLUE || sector == JO_COLOR_HUE_BLUE_TO_MAGENTA ? JO_COLOR_HUE_FULL :
                         sector == JO_COLOR_HUE_GREEN_TO_CYAN ? up : sector == JO_COLOR_HUE_MAGENTA_TO_RED ? down : 0);
}

jo_color                            jo_color_hue(const int hue)
{
    unsigned char                   r;
    unsigned char                   g;
    unsigned char                   b;

    jo_color_hue_rgb(hue, &r, &g, &b);
    return (JO_COLOR_RGB(r, g, b));
}

/** @brief The parts of the mix of jo_color_grid_get(): 5 bits, the room of a component beside the next one */
# define JO_COLOR_GRID_PARTS            (32)
/** @brief A color with a room after each component: green goes to the high half */
# define JO_COLOR_GRID_LOW              (0x7C1F)
# define JO_COLOR_GRID_GREEN            (0x03E0)
# define JO_COLOR_GRID_HALF             (0x02004010)

static  __jo_force_inline unsigned int  jo_color_spread(const unsigned int color)
{
    return ((color & JO_COLOR_GRID_LOW) | ((color & JO_COLOR_GRID_GREEN) << 16));
}

/** @brief A place in a grid of colors: the 4 tables around it, how much each one counts */
typedef struct
{
    const jo_color                  *tables[4];
    unsigned int                    parts[4];
}                                   jo_color_grid_place;

static void                         jo_color_grid_find(const jo_color_grid * const grid, const jo_color * const tables, const jo_fixed x, const jo_fixed y,
                                                       jo_color_grid_place * const place)
{
    int                             column;
    int                             row;
    int                             right;
    int                             down;
    int                             last;
    int                             next;

    last = grid->repeated ? 0 : 1;
    right = JO_CLAMP(x, 0, JO_INT_TO_FIXED(grid->columns - last) - 1);
    down = JO_CLAMP(y, 0, JO_INT_TO_FIXED(grid->rows - last) - 1);
    column = jo_fixed2int(right);
    row = jo_fixed2int(down);
    right = ((right & (JO_FIXED_1 - 1)) * JO_COLOR_GRID_PARTS + JO_FIXED_1 / 2) >> 16;
    down = ((down & (JO_FIXED_1 - 1)) * JO_COLOR_GRID_PARTS + JO_FIXED_1 / 2) >> 16;
    place->parts[3] = (unsigned int)(right * down + JO_COLOR_GRID_PARTS / 2) / JO_COLOR_GRID_PARTS;
    place->parts[2] = (unsigned int)down - place->parts[3];
    place->parts[1] = (unsigned int)right - place->parts[3];
    place->parts[0] = JO_COLOR_GRID_PARTS - place->parts[1] - place->parts[2] - place->parts[3];
    place->tables[0] = tables + (row * grid->columns + column) * grid->colors_count;
    next = (column + 1 < grid->columns ? 1 : 1 - grid->columns) * grid->colors_count;
    place->tables[2] = place->tables[0] + (row + 1 < grid->rows ? 1 : 1 - grid->rows) * grid->columns * grid->colors_count;
    place->tables[1] = place->tables[0] + next;
    place->tables[3] = place->tables[2] + next;
}

void                                jo_color_grid_get(const jo_color_grid * const grid, const jo_fixed x, const jo_fixed y, const int first, const int end,
                                                      jo_color * const colors)
{
    const jo_color                  *top;
    const jo_color                  *bottom;
    const jo_color                  *top_right;
    const jo_color                  *bottom_right;
    const jo_color                  *stop;
    jo_color                        *out;
    unsigned int                    sum;
    unsigned int                    part[4];
    jo_color_grid_place             place;

    jo_color_grid_find(grid, grid->tables, x, y, &place);
    top = place.tables[0] + first;
    top_right = place.tables[1] + first;
    bottom = place.tables[2] + first;
    bottom_right = place.tables[3] + first;
    part[0] = place.parts[0];
    part[1] = place.parts[1];
    part[2] = place.parts[2];
    part[3] = place.parts[3];
    out = colors + first;
    for (stop = top + end - first; top < stop;)
    {
        sum = jo_color_spread(*top++) * part[0] + jo_color_spread(*top_right++) * part[1] + jo_color_spread(*bottom++) * part[2] +
            jo_color_spread(*bottom_right++) * part[3] + JO_COLOR_GRID_HALF;
        sum /= JO_COLOR_GRID_PARTS;
        *out++ = (jo_color)((sum & JO_COLOR_GRID_LOW) | ((sum >> 16) & JO_COLOR_GRID_GREEN));
    }
}

void                                jo_color_gradient(const jo_color_stop * const stops, const int count, jo_color * const colors, const int length)
{
    int                             stop;
    int                             line;
    int                             lines;
    int                             weight;
    int                             step;

#ifdef JO_DEBUG
    if (stops == JO_NULL || colors == JO_NULL || count <= 0)
    {
        jo_core_error("no stops or no colors");
        return ;
    }
#endif
    for (line = 0; line < length && line < stops[0].line; ++line)
        colors[line] = stops[0].color;
    for (stop = 1; stop < count; ++stop)
    {
        if ((lines = stops[stop].line - stops[stop - 1].line) <= 0)
            continue;
        step = ((JO_COLOR_MIX_ONE << JO_GRADIENT_FRACTION_BITS) + lines - 1) / lines;
        for (weight = (line - stops[stop - 1].line) * step; line < length && line < stops[stop].line; ++line, weight += step)
            colors[line] = jo_color_mix(stops[stop - 1].color, stops[stop].color, weight >> JO_GRADIENT_FRACTION_BITS);
    }
    for (; line < length; ++line)
        colors[line] = stops[count - 1].color;
}

/** @brief The channels of a color: 5 bits for each one, red in the low ones */
# define JO_COLOR_CHANNELS                   (3)
# define JO_COLOR_CHANNEL_BITS               (5)
# define JO_COLOR_CHANNEL_MASK               (0x1F)

void                                jo_color_gradient_smooth(const jo_color_stop * const stops, const int count, jo_color * const colors, const int length)
{
    int                             lost[JO_COLOR_CHANNELS];
    int                             stop;
    int                             line;
    int                             lines;
    int                             first;
    int                             last;
    int                             value;
    unsigned int                    color;
    int                             i;

#ifdef JO_DEBUG
    if (stops == JO_NULL || colors == JO_NULL || count <= 0)
    {
        jo_core_error("no stops or no colors");
        return ;
    }
#endif
    // (the channels do not change on the same lines: less light and dark lines)
    for (JO_ZERO(i); i < JO_COLOR_CHANNELS; ++i)
        lost[i] = (2 * i + 1) * JO_FIXED_1 / (2 * JO_COLOR_CHANNELS);
    for (JO_ZERO(line), JO_ZERO(stop); line < length; ++line)
    {
        while (stop < count - 1 && line >= stops[stop + 1].line)
            ++stop;
        lines = stop < count - 1 && line > stops[stop].line ? stops[stop + 1].line - stops[stop].line : 0;
        for (JO_ZERO(color), JO_ZERO(i); i < JO_COLOR_CHANNELS; ++i)
        {
            first = (stops[stop].color >> (i * JO_COLOR_CHANNEL_BITS)) & JO_COLOR_CHANNEL_MASK;
            value = JO_INT_TO_FIXED(first);
            if (lines)
            {
                last = (stops[stop + 1].color >> (i * JO_COLOR_CHANNEL_BITS)) & JO_COLOR_CHANNEL_MASK;
                value += JO_INT_TO_FIXED(last - first) / lines * (line - stops[stop].line);
            }
            value += lost[i];
            lost[i] = value & (JO_FIXED_1 - 1);
            color |= (unsigned int)jo_fixed2int(value) << (i * JO_COLOR_CHANNEL_BITS);
        }
        colors[line] = (jo_color)(color | JO_COLOR_SATURN_MSB);
    }
}

/** @brief Back screen color tables (one color per line), the table displayed changes at each call */
/** @brief The tables of the lines of the back screen: the CPUs are up to 3 frames ahead of the image displayed, its table must not change */
# define JO_VDP2_BACK_TABLES             (4)
static jo_color                     *back_color_lines[JO_VDP2_BACK_TABLES] = {JO_NULL, JO_NULL, JO_NULL, JO_NULL};
static int                          back_color_lines_index = 0;

void                                jo_set_background_line_colors(const jo_color * const colors)
{
    jo_color                        *table;
    volatile jo_color               *tail;
    unsigned int                    offset;
    int                             line;

#ifdef JO_DEBUG
    if (colors == JO_NULL)
    {
        jo_core_error("colors is null");
        return ;
    }
#endif
    // A table of the most lines of a screen: the screen
    // can get more lines than JO_TV_HEIGHT (jo_core_set_screen_resolution()), the VDP2 read after a table of JO_TV_HEIGHT
    back_color_lines_index = (back_color_lines_index + 1) % JO_VDP2_BACK_TABLES;
    // (the memory is full: the tables of the last images are enough, with 3 of them)
    if (back_color_lines_index == 0 && back_color_lines[back_color_lines_index] == JO_NULL &&
        (back_color_lines[back_color_lines_index] = __jo_vdp2_malloc_try(JO_VDP2_LINE_COLOR_TABLE, JO_VDP2_LINE_COLOR_LINES * sizeof(jo_color))) == JO_NULL)
        back_color_lines_index = 1;
    if (back_color_lines[back_color_lines_index] == JO_NULL &&
        (back_color_lines[back_color_lines_index] = jo_vdp2_malloc(JO_VDP2_LINE_COLOR_TABLE, JO_VDP2_LINE_COLOR_LINES * sizeof(jo_color))) == JO_NULL)
    {
#ifdef JO_DEBUG
        jo_core_error("Out of VDP2 memory");
#endif
        return ;
    }
    table = back_color_lines[back_color_lines_index];
    jo_dma_copy(colors, (void *)(JO_VDP2_VRAM | jo_vdp2_vram_offset(table)), JO_TV_HEIGHT * sizeof(jo_color));
    // (the lines after JO_TV_HEIGHT: the last color)
    tail = (volatile jo_color *)(JO_VDP2_VRAM | jo_vdp2_vram_offset(table));
    for (line = JO_TV_HEIGHT; line < JO_MIN(__jo_screen.height, JO_VDP2_LINE_COLOR_LINES); ++line)
        tail[line] = colors[JO_TV_HEIGHT - 1];
    offset = jo_vdp2_vram_offset(table) >> 1;
    // Bit 15: one color per line (applied with the image of the frame)
    JO_VDP2_SET(JO_VDP2_BKTAU, JO_VDP2_BKTAU_LINE_MODE | ((offset >> 16) & 0x7));
    JO_VDP2_SET(JO_VDP2_BKTAL, offset & JO_VDP2_TABLE_ADDRESS_LOW_16BITS_MASK);
}

JO_LOW_WORK_RAM_CODE
void                            __jo_init_vdp2(const jo_color background_color)
{
    jo_vdp2_malloc_init();
    //NBG0
#ifdef JO_COMPILE_WITH_PRINTF_SUPPORT
    jo_init_nbg0_printf();
    JO_SET_FLAGS(screen_flags, JO_NBG0_SCREEN);
#else
    JO_ZERO(screen_flags);
#endif
    //NBG1: its bitmap at its first use (see __jo_vdp2_reserve_nbg1_bitmap()), or now as before
    __jo_vdp2_nbg1_bitmap_reserved = false;
    nbg1_pages[0] = JO_NULL;
    nbg1_pages[1] = JO_NULL;
    nbg1_shown_page = 0;
    __jo_vdp2_nbg1_swapping = false;
#ifdef JO_COMPATIBILITY_NBG1_BITMAP_AT_INIT
    __jo_vdp2_nbg1_bitmap = jo_vdp2_malloc(JO_VDP2_RAM_BITMAP_NBG1, JO_VDP2_WIDTH * JO_VDP2_HEIGHT * sizeof(*__jo_vdp2_nbg1_bitmap));
    jo_vdp2_set_bitmap(JO_VDP2_SCREEN_NBG1, JO_VDP2_COLOR_32768, JO_VDP2_SIZE, __jo_vdp2_nbg1_bitmap);
    JO_ADD_FLAG(screen_flags, JO_NBG1_SCREEN);
    __jo_vdp2_nbg1_bitmap_reserved = true;
#endif
    //OTHER
    jo_set_default_background_color(background_color);
    jo_vdp2_set_displayed_screens(screen_flags);
}

static  __jo_force_inline void  __jo_switch_to_bitmap_mode(void)
{
#ifndef JO_COMPILE_WITH_PRINTF_SUPPORT
    if (nbg0_cell != JO_NULL)
    {
        jo_vdp2_free(nbg0_cell);
        nbg0_cell = JO_NULL;
    }
    if (nbg0_map != JO_NULL)
    {
        jo_vdp2_free(nbg0_map);
        nbg0_map = JO_NULL;
    }
#endif
    if (nbg1_cell != JO_NULL)
    {
        jo_vdp2_free(nbg1_cell);
        nbg1_cell = JO_NULL;
    }
    if (nbg1_map != JO_NULL)
    {
        jo_vdp2_free(nbg1_map);
        nbg1_map = JO_NULL;
    }
    if (rbg0_cell_b != JO_NULL)
    {
        jo_vdp2_free(rbg0_cell_b);
        rbg0_cell_b = JO_NULL;
    }
    if (rbg0_cell_a != JO_NULL)
    {
        jo_vdp2_free(rbg0_cell_a);
        rbg0_cell_a = JO_NULL;
    }
    if (rbg0_map_a != JO_NULL)
    {
        jo_vdp2_free(rbg0_map_a);
        rbg0_map_a = JO_NULL;
    }
    if (rbg0_map_a_border != JO_NULL)
    {
        jo_vdp2_free(rbg0_map_a_border);
        rbg0_map_a_border = JO_NULL;
        __jo_vdp2_rotation_island_map = 0;
    }
    if (rbg0_map_b != JO_NULL)
    {
        jo_vdp2_free(rbg0_map_b);
        rbg0_map_b = JO_NULL;
    }
}

static  __jo_force_inline void  __jo_switch_to_8bits_mode(void)
{
    if (__jo_vdp2_nbg1_bitmap != JO_NULL)
    {
        jo_vdp2_disable_nbg1_double_buffer();
        jo_vdp2_free(__jo_vdp2_nbg1_bitmap);
        __jo_vdp2_nbg1_bitmap = JO_NULL;
        // Reserved again (at the start of the bank A0, cleared) before the next drawing in it
        __jo_vdp2_nbg1_bitmap_reserved = false;
    }
}

/*
 ██████╗███████╗██╗             ██╗    ███╗   ███╗ █████╗ ██████╗
██╔════╝██╔════╝██║            ██╔╝    ████╗ ████║██╔══██╗██╔══██╗
██║     █████╗  ██║           ██╔╝     ██╔████╔██║███████║██████╔╝
██║     ██╔══╝  ██║          ██╔╝      ██║╚██╔╝██║██╔══██║██╔═══╝
╚██████╗███████╗███████╗    ██╔╝       ██║ ╚═╝ ██║██║  ██║██║
 ╚═════╝╚══════╝╚══════╝    ╚═╝        ╚═╝     ╚═╝╚═╝  ╚═╝╚═╝
*/

#define CELL_WIDTH              (8)
#define CELL_HEIGHT             (8)
#define CELL_SIZE               (CELL_WIDTH * CELL_HEIGHT)
#define CELL_COUNT_PER_ROW      (64)
#define MAP_LENGTH              (512 * 8)
/** @brief Characters (32 bytes) of a cell of 256 colors and of a cell of 32768 colors */
#define CELL_CHARACTERS_256     (2)
#define CELL_CHARACTERS_32768   (4)

void                            jo_img_to_vdp2_cells(const jo_img_8bits * const img, const bool vertical_flip, unsigned char *cell)
{
    const unsigned char         *data;
    const unsigned char         *p;
    unsigned int                *words;
    register int                x;
    register int                y;
    register int                c;
    register int                i;
    int                         width;
    int                         height;
    int                         step;

#ifdef JO_DEBUG
        if (img == JO_NULL)
        {
            jo_core_error("img is null");
            return ;
        }
        if (JO_MOD_POW2(img->width, 8) != 0)
        {
            jo_core_error("Image width must be multiple of 8");
            return ;
        }
        if (JO_MOD_POW2(img->height, 8) != 0)
        {
            jo_core_error("Image height must be multiple of 8");
            return ;
        }
#endif
    // Each group of 8 bytes of a cell: a column of the image, 8 rows (the image turned: its columns are the rows of the
    // screen), the columns from the right without vertical flip. Written by 4 pixels (the VRAM: a write of 32 bits costs a
    // write of 8 bits, 148 ms for 512 x 256 pixels written by bytes) when the cells are aligned on 4 bytes
    data = img->data;
    width = img->width;
    height = img->height;
    step = vertical_flip ? 1 : -1;
    words = (unsigned int *)cell;
    for (JO_ZERO(x); x < width; x += CELL_WIDTH)
    {
        for (JO_ZERO(y); y < height; y += CELL_HEIGHT)
        {
            p = data + y * width + (vertical_flip ? x : width - x - 1);
            for (JO_ZERO(c); c < CELL_WIDTH; ++c, p += step)
            {
                if (((unsigned int)cell & 3) == 0)
                {
                    *words++ = ((unsigned int)p[0] << 24) | ((unsigned int)p[width] << 16) | ((unsigned int)p[2 * width] << 8) | p[3 * width];
                    *words++ = ((unsigned int)p[4 * width] << 24) | ((unsigned int)p[5 * width] << 16) | ((unsigned int)p[6 * width] << 8) |
                               p[7 * width];
                }
                else
                    for (JO_ZERO(i); i < CELL_HEIGHT; ++i)
                        cell[(x * height + y * CELL_WIDTH + c * CELL_HEIGHT) + i] = p[i * width];
            }
        }
    }
}


/** @brief Write an image of 32768 colors in cells of 32768 colors (the layout of jo_img_to_vdp2_cells(): the image turned
 *  clockwise, 2 pixels by write)
 *  @param img Image (width and height multiples of 8)
 *  @param vertical_flip Flip the image vertically
 *  @param cell The cells (VRAM, aligned on 4 bytes)
 */
static void                     jo_img_16bits_to_vdp2_cells(const jo_img * const img, const bool vertical_flip, jo_color *cell)
{
    const jo_color              *p;
    unsigned int                *words;
    register int                x;
    register int                y;
    register int                c;
    register int                i;
    int                         width;
    int                         step;

#ifdef JO_DEBUG
    if (img == JO_NULL)
    {
        jo_core_error("img is null");
        return ;
    }
    if (JO_MOD_POW2(img->width, CELL_WIDTH) != 0 || JO_MOD_POW2(img->height, CELL_HEIGHT) != 0)
    {
        jo_core_error("Image width and height must be multiples of 8");
        return ;
    }
#endif
    width = img->width;
    step = vertical_flip ? 1 : -1;
    words = (unsigned int *)cell;
    for (JO_ZERO(x); x < width; x += CELL_WIDTH)
        for (JO_ZERO(y); y < img->height; y += CELL_HEIGHT)
        {
            p = img->data + y * width + (vertical_flip ? x : width - x - 1);
            for (JO_ZERO(c); c < CELL_WIDTH; ++c, p += step)
                for (JO_ZERO(i); i < CELL_HEIGHT; i += 2)
                    *words++ = ((unsigned int)p[i * width] << 16) | p[(i + 1) * width];
        }
}

/** @brief Fill the map of an image (repeated in the 64 x 64 cells of the page)
 *  @param width Width of the image (turned clockwise: its columns are the rows of the screen)
 *  @param height Height of the image
 *  @param map Map (64 x 64 entries of 1 word)
 *  @param palette_id Palette (cells of 16, 256 or 2048 colors)
 *  @param map_offset Character number of the first cell of the image
 *  @param blank_cell Without repeat: the cell after the image (index from the first cell), shown out of the image; -1:
 *  the image is repeated
 *  @param cell_characters Characters of a cell (CELL_CHARACTERS_256 or CELL_CHARACTERS_32768)
 */
static void                     __jo_create_map_blank(const int width, const int height, unsigned short *map, const unsigned short palette_id,
                                                      const int map_offset, const int blank_cell, const int cell_characters)
{
    register int                x;
    register int                y;
    register int                x2;
    register int                y2;
    register int                i;
    unsigned short              paloff;

    paloff = JO_MULT_BY_4096(palette_id);
    y = JO_DIV_BY_8(height);
    x = JO_DIV_BY_8(width);
    JO_ZERO(y2);
    JO_ZERO(x2);
    for (JO_ZERO(i); i < MAP_LENGTH; ++i)
    {
        if (i != 0 && JO_MOD_POW2(i, CELL_COUNT_PER_ROW) == 0)
        {
            ++x2;
            // (each row of the map starts with the first cell of a row of the image: the images whose cells count doesn't
            // divide 64 were displayed scrambled)
            JO_ZERO(y2);
        }
        if (x2 >= x)
            JO_ZERO(x2);
        if (blank_cell >= 0 && (i / CELL_COUNT_PER_ROW >= x || JO_MOD_POW2(i, CELL_COUNT_PER_ROW) >= y))
            *map = ((blank_cell * cell_characters) | paloff) + map_offset;
        else
            *map = (((y2 + x2 * y) * cell_characters) | paloff) + map_offset;
        ++map;
        ++y2;
        if (y2 >= y)
            JO_ZERO(y2);
    }
}

static  __jo_force_inline void  __jo_create_map(const jo_img_8bits * const img, unsigned short *map, const unsigned short palette_id, const int map_offset)
{
    __jo_create_map_blank(img->width, img->height, map, palette_id, map_offset, -1, CELL_CHARACTERS_256);
}


/*
██████╗ ██████╗  ██████╗  ██████╗
██╔══██╗██╔══██╗██╔════╝ ██╔═████╗
██████╔╝██████╔╝██║  ███╗██║██╔██║
██╔══██╗██╔══██╗██║   ██║████╔╝██║
██║  ██║██████╔╝╚██████╔╝╚██████╔╝
╚═╝  ╚═╝╚═════╝  ╚═════╝  ╚═════╝
*/


/** @brief The colors of the cells of RBG0 (both planes): JO_VDP2_COLOR_256 or JO_VDP2_COLOR_32768 */
static unsigned char            rbg0_colors = JO_VDP2_COLOR_256;

/** @brief The colors of the cells of RBG0 (one mode for both planes)
 *  @param colors JO_VDP2_COLOR_256 or JO_VDP2_COLOR_32768
 *  @param other_plane The cells of the other plane (JO_NULL: none)
 */
static void                     jo_vdp2_set_rbg0_colors(const unsigned char colors, const unsigned char * const other_plane)
{
#ifdef JO_DEBUG
    if (other_plane != JO_NULL && colors != rbg0_colors)
        jo_core_error("The planes A and B of RBG0 must have the same colors (8 or 16 bits)");
#else
    JO_UNUSED_ARG(other_plane);
#endif
    rbg0_colors = colors;
    jo_vdp2_set_character_mode(JO_VDP2_SCREEN_RBG0, colors, 0);
}

/** @brief The map and the cells of the plane A of RBG0 for a new image
 *  @param repeat The image repeated, else transparent around it
 *  @param bytes Size of the cells
 *  @param colors JO_VDP2_COLOR_256 or JO_VDP2_COLOR_32768
 *  @return false if the VRAM is full
 */
static bool                     jo_vdp2_prepare_rbg0_plane_a(const bool repeat, const unsigned int bytes, const unsigned char colors)
{
    __jo_vdp2_rotation_island_map = 0;
    if (rbg0_map_a == JO_NULL)
        rbg0_map_a = (unsigned short *)jo_vdp2_malloc(JO_VDP2_RAM_MAP_RBG0, JO_VDP2_MAP_SIZE);
    jo_vdp2_set_rotation_map(0, rbg0_map_a);
    JO_VDP2_SET_BITS(JO_VDP2_PLSZ, JO_VDP2_OVER_MODE_MASK << JO_VDP2_PLSZ_RA_OVER_SHIFT,
                     (repeat ? JO_VDP2_OVER_MODE_REPEAT : JO_VDP2_OVER_MODE_TRANSPARENT) << JO_VDP2_PLSZ_RA_OVER_SHIFT);
    // The previous image is replaced (the image size can change)
    if (rbg0_cell_a != JO_NULL)
        jo_vdp2_free(rbg0_cell_a);
    // (the bitmap of NBG1 is freed first: the cells of the rotation screen go to the bank A0, not after it)
    __jo_switch_to_8bits_mode();
    rbg0_cell_a = (unsigned char *)jo_vdp2_malloc(JO_VDP2_RAM_CELL_RBG0, bytes);
    jo_vdp2_set_rbg0_colors(colors, rbg0_cell_b);
    return (rbg0_map_a != JO_NULL && rbg0_cell_a != JO_NULL);
}

/** @brief The map and the cells of the plane B of RBG0 for a new image (see jo_vdp2_prepare_rbg0_plane_a()) */
static bool                     jo_vdp2_prepare_rbg0_plane_b(const bool repeat, const unsigned int bytes, const unsigned char colors)
{
    if (rbg0_map_b == JO_NULL)
        rbg0_map_b = (unsigned short *)jo_vdp2_malloc(JO_VDP2_RAM_MAP_RBG0, JO_VDP2_MAP_SIZE);
    jo_vdp2_set_rotation_map(1, rbg0_map_b);
    rbg0_over_mode_b = repeat ? JO_VDP2_OVER_MODE_REPEAT : JO_VDP2_OVER_MODE_TRANSPARENT;
    JO_VDP2_SET_BITS(JO_VDP2_PLSZ, JO_VDP2_OVER_MODE_MASK << JO_VDP2_PLSZ_RB_OVER_SHIFT, rbg0_over_mode_b << JO_VDP2_PLSZ_RB_OVER_SHIFT);
    // The previous image is replaced (the image size can change)
    if (rbg0_cell_b != JO_NULL)
        jo_vdp2_free(rbg0_cell_b);
    // (the bitmap of NBG1 is freed first: the cells of the rotation screen go to the bank A0, not after it)
    __jo_switch_to_8bits_mode();
    rbg0_cell_b = (unsigned char *)jo_vdp2_malloc(JO_VDP2_RAM_CELL_RBG0, bytes);
    jo_vdp2_set_rbg0_colors(colors, rbg0_cell_a);
    return (rbg0_map_b != JO_NULL && rbg0_cell_b != JO_NULL);
}

void                            jo_vdp2_replace_rbg0_plane_a_8bits_image(jo_img_8bits *img, bool vertical_flip)
{
    jo_img_to_vdp2_cells(img, vertical_flip, rbg0_cell_a);
}

void                            jo_vdp2_replace_rbg0_plane_b_8bits_image(jo_img_8bits *img, bool vertical_flip)
{
    jo_img_to_vdp2_cells(img, vertical_flip, rbg0_cell_b);
}


void                            jo_vdp2_set_rbg0_plane_a_8bits_image(jo_img_8bits *img, int palette_id, bool repeat, bool vertical_flip)
{
#ifdef JO_DEBUG
    // (-1: the palette of jo_create_palette() with the color RAM full)
    if (__JO_INDEX_IS_WRONG(palette_id, JO_PALETTE_MAX, "palette id"))
        return;
#endif
    if (!jo_vdp2_prepare_rbg0_plane_a(repeat, img->width * img->height, JO_VDP2_COLOR_256))
        return ;
    jo_img_to_vdp2_cells(img, vertical_flip, rbg0_cell_a);
	__jo_create_map(img, rbg0_map_a, palette_id, JO_VDP2_CELL_TO_MAP_OFFSET(rbg0_cell_a));
}

void                            jo_vdp2_set_rbg0_plane_a_8bits_island(jo_img_8bits *img, int palette_id, bool vertical_flip)
{
    unsigned short                  border;
    int                             i;

#ifdef JO_DEBUG
    // (-1: the palette of jo_create_palette() with the color RAM full)
    if (__JO_INDEX_IS_WRONG(palette_id, JO_PALETTE_MAX, "palette id"))
        return;
#endif
    jo_vdp2_set_rbg0_plane_a_8bits_image(img, palette_id, true, vertical_flip);
    if (rbg0_map_a == JO_NULL || rbg0_cell_a == JO_NULL)
        return;
    __jo_create_map_blank(img->width, img->height, rbg0_map_a, palette_id, JO_VDP2_CELL_TO_MAP_OFFSET(rbg0_cell_a), 0,
                          CELL_CHARACTERS_256);
    border = (unsigned short)(JO_MULT_BY_4096(palette_id) + JO_VDP2_CELL_TO_MAP_OFFSET(rbg0_cell_a));
    // The 15 other planes: the border cell only (in the same 512 KB as the map of the image, see MPOFR)
    if (rbg0_map_a_border == JO_NULL)
        rbg0_map_a_border = (unsigned short *)jo_vdp2_malloc(JO_VDP2_RAM_MAP_RBG0, JO_VDP2_MAP_SIZE);
    if (rbg0_map_a_border != JO_NULL)
    {
        for (i = 0; i < MAP_LENGTH; ++i)
            rbg0_map_a_border[i] = border;
        __jo_vdp2_rotation_island_map = jo_vdp2_vram_offset(rbg0_map_a_border);
        jo_vdp2_update_rotation_map_registers();
    }
    JO_VDP2_SET(JO_VDP2_OVPNRA, border);
    JO_VDP2_SET_BITS(JO_VDP2_PLSZ, JO_VDP2_OVER_MODE_MASK << JO_VDP2_PLSZ_RA_OVER_SHIFT,
                     JO_VDP2_OVER_MODE_CHARACTER << JO_VDP2_PLSZ_RA_OVER_SHIFT);
}

void                            jo_vdp2_set_rbg0_plane_b_8bits_image(jo_img_8bits *img, int palette_id, bool repeat, bool vertical_flip)
{
#ifdef JO_DEBUG
    // (-1: the palette of jo_create_palette() with the color RAM full)
    if (__JO_INDEX_IS_WRONG(palette_id, JO_PALETTE_MAX, "palette id"))
        return;
#endif
    if (!jo_vdp2_prepare_rbg0_plane_b(repeat, img->width * img->height, JO_VDP2_COLOR_256))
        return ;
    jo_img_to_vdp2_cells(img, vertical_flip, rbg0_cell_b);
	__jo_create_map(img, rbg0_map_b, palette_id, JO_VDP2_CELL_TO_MAP_OFFSET(rbg0_cell_b));
    // Plane B is displayed where the coefficient of plane A is transparent
    JO_VDP2_SET(JO_VDP2_RPMD, JO_VDP2_ROTATION_COEFFICIENT);
}

void                            jo_vdp2_set_rbg0_plane_a_16bits_image(const jo_img * const img, const bool repeat, const bool vertical_flip)
{
    if (!jo_vdp2_prepare_rbg0_plane_a(repeat, JO_MULT_BY_2(img->width * img->height), JO_VDP2_COLOR_32768))
        return ;
    jo_img_16bits_to_vdp2_cells(img, vertical_flip, (jo_color *)rbg0_cell_a);
    __jo_create_map_blank(img->width, img->height, rbg0_map_a, 0, JO_VDP2_CELL_TO_MAP_OFFSET(rbg0_cell_a), -1, CELL_CHARACTERS_32768);
}

void                            jo_vdp2_set_rbg0_plane_b_16bits_image(const jo_img * const img, const bool repeat, const bool vertical_flip)
{
    if (!jo_vdp2_prepare_rbg0_plane_b(repeat, JO_MULT_BY_2(img->width * img->height), JO_VDP2_COLOR_32768))
        return ;
    jo_img_16bits_to_vdp2_cells(img, vertical_flip, (jo_color *)rbg0_cell_b);
    __jo_create_map_blank(img->width, img->height, rbg0_map_b, 0, JO_VDP2_CELL_TO_MAP_OFFSET(rbg0_cell_b), -1, CELL_CHARACTERS_32768);
    // Plane B is displayed where the coefficient of plane A is transparent
    JO_VDP2_SET(JO_VDP2_RPMD, JO_VDP2_ROTATION_COEFFICIENT);
}

void                            jo_vdp2_replace_rbg0_plane_a_16bits_image(const jo_img * const img, const bool vertical_flip)
{
    jo_img_16bits_to_vdp2_cells(img, vertical_flip, (jo_color *)rbg0_cell_a);
}

void                            jo_vdp2_replace_rbg0_plane_b_16bits_image(const jo_img * const img, const bool vertical_flip)
{
    jo_img_16bits_to_vdp2_cells(img, vertical_flip, (jo_color *)rbg0_cell_b);
}

void                            jo_vdp2_set_rbg0_far_limit(const int max_zoom_out)
{
    unsigned int                first;
    unsigned int                previous;

    // Coefficient 128 / (e - origin) > max_zoom_out: transparent
    first = JO_VDP2_KTABLE_ORIGIN + (max_zoom_out > 0 ? JO_MAX(2, (JO_VDP2_KTABLE_SCALE + max_zoom_out - 1) / max_zoom_out) : 2);
    if (first == __jo_vdp2_ktable_first_entry)
        return ;
    previous = __jo_vdp2_ktable_first_entry;
    __jo_vdp2_ktable_first_entry = first;
    // Only the entries between the previous and the new limit change (the rest of the table is the same)
    if (rbg0_ktable != JO_NULL)
        jo_vdp2_make_coefficient_entries(rbg0_ktable, JO_MIN(previous, first), JO_MAX(previous, first));
}

void                            jo_vdp2_enable_rbg0(void)
{
    __jo_switch_to_8bits_mode();

    if (rbg0_rtable == JO_NULL)
    {
        rbg0_rtable = jo_vdp2_malloc_autosize(JO_VDP2_RAM_RTABLE);
        if (rbg0_rtable == JO_NULL)
            return;
    }

    jo_vdp2_init_rotation_parameters(rbg0_rtable);

    if (rbg0_ktable == JO_NULL)
    {
        rbg0_ktable = jo_vdp2_malloc_autosize(JO_VDP2_RAM_KTABLE);
        if (rbg0_ktable == JO_NULL)
            return;
    }

    jo_vdp2_make_coefficient_table(rbg0_ktable);
    jo_vdp2_set_coefficient_table(rbg0_ktable);
    jo_vdp2_set_character_mode(JO_VDP2_SCREEN_RBG0, rbg0_colors, 0);
    // Rotation parameter A only: where plane A is transparent (above the horizon), the screens below are visible.
    // The plane B is used when an image is set (jo_vdp2_set_rbg0_plane_b_8bits_image(), before or after this call)
    JO_VDP2_SET(JO_VDP2_RPMD, rbg0_cell_b != JO_NULL ? JO_VDP2_ROTATION_COEFFICIENT : JO_VDP2_ROTATION_PARAMETER_A);
    jo_vdp2_set_plane_size(JO_VDP2_SCREEN_RBG0, 0);
    // Plane size of the rotation parameter B
    JO_VDP2_SET_BITS(JO_VDP2_PLSZ, JO_VDP2_PLANE_SIZE_MASK << JO_VDP2_PLSZ_RB_PLANE_SIZE_SHIFT, 0);
    jo_vdp2_update_rotation_map_registers();

    // The NBG1 bitmap (512 x 256 pixels from the bank A0) overlaps the coefficient table (bank A1):
    // it is hidden, otherwise the table is displayed where the plane is transparent (above the horizon)
    if (__jo_vdp2_screens[JO_VDP2_SCREEN_NBG1].bitmap)
        JO_REMOVE_FLAG(screen_flags, JO_NBG1_SCREEN);
    JO_ADD_FLAG(screen_flags, JO_RBG0_SCREEN);
    jo_vdp2_set_displayed_screens(screen_flags);
}

void                            jo_vdp2_disable_rbg0(void)
{
    bool                        was;

    // (the VDP2 reads the tables until the registers are written: now, not at the next VBLANK nor with the image)
    was = jo_vdp2_now_begin();
    JO_REMOVE_FLAG(screen_flags, JO_RBG0_SCREEN);
    jo_vdp2_set_displayed_screens(screen_flags);
    JO_VDP2_SET(JO_VDP2_RPMD, JO_VDP2_ROTATION_PARAMETER_A);
    jo_vdp2_now_end(was);
    // (the parameters waiting are not copied into the table freed)
    jo_vdp2_rparams_forget();
    if (rbg0_ktable != JO_NULL)
    {
        jo_vdp2_free(rbg0_ktable);
        rbg0_ktable = JO_NULL;
    }

    if (rbg0_rtable != JO_NULL)
    {
        jo_vdp2_free(rbg0_rtable);
        rbg0_rtable = JO_NULL;
    }
}


/*
███╗   ██╗██████╗  ██████╗  ██████╗
████╗  ██║██╔══██╗██╔════╝ ██╔═████╗
██╔██╗ ██║██████╔╝██║  ███╗██║██╔██║
██║╚██╗██║██╔══██╗██║   ██║████╔╝██║
██║ ╚████║██████╔╝╚██████╔╝╚██████╔╝
╚═╝  ╚═══╝╚═════╝  ╚═════╝  ╚═════╝
*/

#ifdef JO_COMPILE_WITH_PRINTF_SUPPORT
JO_LOW_WORK_RAM_CODE
void                     jo_init_nbg0_printf(void)
{
    jo_vdp2_init_printf_font();
    jo_set_printf_palette_color(JO_COLOR_INDEX_White, JO_COLOR_White);
    jo_set_printf_palette_color(JO_COLOR_INDEX_Black, JO_COLOR_Black);
    jo_set_printf_palette_color(JO_COLOR_INDEX_Red, JO_COLOR_Red);
    jo_set_printf_palette_color(JO_COLOR_INDEX_Green, JO_COLOR_Green);
    jo_set_printf_palette_color(JO_COLOR_INDEX_Yellow, JO_COLOR_Yellow);
    jo_set_printf_palette_color(JO_COLOR_INDEX_Blue, JO_COLOR_Blue);
    jo_set_printf_palette_color(JO_COLOR_INDEX_Purple, JO_COLOR_Purple);
    jo_set_printf_color_index(0);
}

JO_LOW_WORK_RAM_CODE
void                     jo_vdp2_free_printf(void)
{
    unsigned int         sr;

    if (__jo_vdp2_printf_freed)
        return;
    // (the text waiting for its image is lost)
    sr = __jo_core_disable_interrupts();
    __jo_vdp2_cells_tail = __jo_vdp2_cells_head;
    __jo_vdp2_printf_freed = true;
    __jo_core_restore_interrupts(sr);
    JO_REMOVE_FLAG(screen_flags, JO_NBG0_SCREEN);
    jo_vdp2_set_displayed_screens(screen_flags);
    __jo_vdp2_free_printf_memory();
}

JO_LOW_WORK_RAM_CODE
void                     __jo_vdp2_restore_printf(void)
{
    if (!__jo_vdp2_printf_freed)
        return;
    __jo_vdp2_printf_freed = false;
    jo_init_nbg0_printf();
    JO_ADD_FLAG(screen_flags, JO_NBG0_SCREEN);
    jo_vdp2_set_displayed_screens(screen_flags);
}
#else
void			                jo_vdp2_set_nbg0_8bits_image(jo_img_8bits *img, int palette_id, bool vertical_flip, bool enabled)
{
#ifdef JO_DEBUG
    // (-1: the palette of jo_create_palette() with the color RAM full)
    if (__JO_INDEX_IS_WRONG(palette_id, JO_PALETTE_MAX, "palette id"))
        return;
#endif
    __jo_switch_to_8bits_mode();
    if (nbg0_cell != JO_NULL)
    {
        jo_vdp2_free(nbg0_cell);
        nbg0_cell = JO_NULL;
    }
    jo_vdp2_set_plane_size(JO_VDP2_SCREEN_NBG0, 0);
    jo_vdp2_set_character_mode(JO_VDP2_SCREEN_NBG0, JO_VDP2_COLOR_256, 0);
    if (nbg0_map == JO_NULL)
        nbg0_map = (unsigned short *)jo_vdp2_malloc(JO_VDP2_RAM_MAP_NBG0, JO_VDP2_MAP_SIZE);
    jo_vdp2_set_map(JO_VDP2_SCREEN_NBG0, nbg0_map);
    nbg0_cell = (unsigned char *)jo_vdp2_malloc(JO_VDP2_RAM_CELL_NBG0, img->width * img->height);
    if (nbg0_map == JO_NULL || nbg0_cell == JO_NULL)
        return ;
    jo_vdp2_set_cell(JO_VDP2_SCREEN_NBG0, nbg0_cell, JO_VDP2_PATTERN_1WORD | JO_VDP2_PATTERN_12BIT);
    jo_img_to_vdp2_cells(img, vertical_flip, nbg0_cell);
	__jo_create_map(img, nbg0_map, palette_id, JO_VDP2_CELL_TO_MAP_OFFSET(nbg0_cell));
	if (enabled)
    {
        JO_ADD_FLAG(screen_flags, JO_NBG0_SCREEN);
        jo_vdp2_set_displayed_screens(screen_flags);
    }
}
#endif

void                            jo_vdp2_disable_nbg0_line_scroll(void)
{
    bool                        was;

    // The VDP2 must stop reading the table before it is freed (the registers: written now, not at the next VBLANK)
    was = jo_vdp2_now_begin();
    JO_VDP2_SET_BITS(JO_VDP2_SCRCTL, JO_VDP2_SCRCTL_NBG0_MASK, 0);
    jo_vdp2_now_end(was);
    if (nbg0_scroll_table != JO_NULL)
    {
        jo_vdp2_free(nbg0_scroll_table);
        nbg0_scroll_table = JO_NULL;
    }
}


void                            jo_vdp2_compute_nbg0_line_scroll(unsigned short offset)
{
    if (nbg0_scroll_table == JO_NULL)
    {
#ifdef JO_DEBUG
        jo_core_error("Call jo_vdp2_enable_nbg0_line_scroll() first");
#endif
        return ;
    }
    jo_vdp2_set_line_scroll_table(JO_VDP2_SCREEN_NBG0, nbg0_scroll_table + offset);
}

int                             *jo_vdp2_enable_nbg0_line_scroll(void)
{
    __jo_switch_to_8bits_mode();
    if (nbg0_scroll_table == JO_NULL)
        nbg0_scroll_table = jo_vdp2_malloc(JO_VDP2_RAM_LINE_SCROLL, JO_NBG0_SCROLL_TABLE_SIZE * sizeof(int));
    if (nbg0_scroll_table == JO_NULL)
        return (JO_NULL);
    JO_VDP2_SET_BITS(JO_VDP2_SCRCTL, JO_VDP2_SCRCTL_NBG0_MASK, JO_VDP2_LINE_SCROLL_HORIZONTAL);
    jo_vdp2_set_line_scroll_table(JO_VDP2_SCREEN_NBG0, nbg0_scroll_table);
    return (nbg0_scroll_table);
}


/*
███╗   ██╗██████╗  ██████╗  ██╗
████╗  ██║██╔══██╗██╔════╝ ███║
██╔██╗ ██║██████╔╝██║  ███╗╚██║
██║╚██╗██║██╔══██╗██║   ██║ ██║
██║ ╚████║██████╔╝╚██████╔╝ ██║
╚═╝  ╚═══╝╚═════╝  ╚═════╝  ╚═╝
*/

/** @brief Draw a line in a bitmap, without its pixels outside of it
 *  @param bitmap Its first pixel
 *  @param width Pixels of a line of the bitmap
 *  @param height Lines of the bitmap
 *  @param color A jo_color, or an index
 *  @param indexed A pixel is an index (1 byte)
 */
static __jo_force_inline void   jo_vdp2_draw_line(void * const bitmap, const int width, const int height, int x0, int y0, const int x1, const int y1,
                                                  const unsigned int color, const bool indexed)
{
    int                         dx;
    int                         sx;
    int                         dy;
    int                         sy;
    int                         err;
    int                         e2;
    bool                        inside;

    // The pixels outside the bitmap are skipped (they were written in the other banks of the VRAM, or before the VRAM): a
    // line all on one side of it is not walked
    inside = (unsigned int)x0 < (unsigned int)width && (unsigned int)x1 < (unsigned int)width &&
             (unsigned int)y0 < (unsigned int)height && (unsigned int)y1 < (unsigned int)height;
    if (!inside && ((x0 < 0 && x1 < 0) || (y0 < 0 && y1 < 0) || (x0 >= width && x1 >= width) || (y0 >= height && y1 >= height)))
        return;
    dx = JO_ABS(x1 - x0);
    sx = x0 < x1 ? 1 : -1;
    dy = JO_ABS(y1 - y0);
    sy = y0 < y1 ? 1 : -1;
    if (dx == dy)
        JO_ZERO(err);
    else
        err = JO_DIV_BY_2(dx > dy ? dx : -dy);
    for (;;)
    {
        if (inside || ((unsigned int)x0 < (unsigned int)width && (unsigned int)y0 < (unsigned int)height))
        {
            if (indexed)
                ((unsigned char *)bitmap)[x0 + y0 * width] = (unsigned char)color;
            else
                ((jo_color *)bitmap)[x0 + y0 * width] = (jo_color)color;
        }
        if (x0 == x1 && y0 == y1)
            break;
        e2 = err;
        if (e2 > -dx)
        {
            err -= dy;
            x0 += sx;
        }
        if (e2 < dy)
        {
            err += dx;
            y0 += sy;
        }
    }
}

void                            jo_vdp2_draw_bitmap_nbg1_line(int x0, int y0, int x1, int y1, const jo_color color)
{
    if (!jo_vdp2_nbg1_bitmap_ready())
        return;
    jo_vdp2_draw_line(__jo_vdp2_nbg1_bitmap, JO_VDP2_WIDTH, JO_VDP2_HEIGHT, x0, y0, x1, y1, color, false);
    jo_vdp2_display_nbg1();
}

/** @brief Draw the 8 pixels of a circle at the same angle from its axes, or the 4 rows of its disc
 *  @param a Distance from its center on an axis, b on the other one
 *  @param both The rows at the distance a too (once for each a)
 */
static void                     jo_vdp2_draw_circle_step(const int x, const int y, const int a, const int b, const unsigned int color,
                                                         const bool indexed, const bool filled, const bool both)
{
    int                         i;
    int                         far;
    int                         near;

    for (JO_ZERO(i); i < 2; ++i)
    {
        far = i ? -a : a;
        near = i ? -b : b;
        if (filled)
        {
            if (indexed)
                jo_vdp2_fill_bitmap_nbg1_8bits_rect(x - a, y + near, 2 * a + 1, 1, (unsigned char)color);
            else
                jo_vdp2_fill_bitmap_nbg1_rect(x - a, y + near, 2 * a + 1, 1, (jo_color)color);
            if (both && indexed)
                jo_vdp2_fill_bitmap_nbg1_8bits_rect(x - b, y + far, 2 * b + 1, 1, (unsigned char)color);
            else if (both)
                jo_vdp2_fill_bitmap_nbg1_rect(x - b, y + far, 2 * b + 1, 1, (jo_color)color);
        }
        else if (indexed)
        {
            jo_vdp2_put_pixel_bitmap_nbg1_8bits(x + a, y + near, (unsigned char)color);
            jo_vdp2_put_pixel_bitmap_nbg1_8bits(x - a, y + near, (unsigned char)color);
            jo_vdp2_put_pixel_bitmap_nbg1_8bits(x + b, y + far, (unsigned char)color);
            jo_vdp2_put_pixel_bitmap_nbg1_8bits(x - b, y + far, (unsigned char)color);
        }
        else
        {
            jo_vdp2_put_pixel_bitmap_nbg1(x + a, y + near, (jo_color)color);
            jo_vdp2_put_pixel_bitmap_nbg1(x - a, y + near, (jo_color)color);
            jo_vdp2_put_pixel_bitmap_nbg1(x + b, y + far, (jo_color)color);
            jo_vdp2_put_pixel_bitmap_nbg1(x - b, y + far, (jo_color)color);
        }
    }
}

/** @brief Draw a circle or its disc: an eighth of it walked with integers, the other ones by symmetry */
static void                     jo_vdp2_draw_circle(const int x, const int y, const int radius, const unsigned int color, const bool indexed,
                                                    const bool filled)
{
    int                         a = radius;
    int                         b;
    int                         error = 1 - radius;
    bool                        nearer;

    for (JO_ZERO(b); b <= a; ++b)
    {
        nearer = error >= 0;
        jo_vdp2_draw_circle_step(x, y, a, b, color, indexed, filled, nearer || b + 1 > a);
        if (nearer)
            error -= 2 * --a;
        error += 2 * b + 3;
    }
}

void                            jo_vdp2_draw_bitmap_nbg1_circle(const int x, const int y, const int radius, const jo_color color)
{
    if (!jo_vdp2_nbg1_bitmap_ready())
        return;
    jo_vdp2_draw_circle(x, y, radius, color, false, false);
    jo_vdp2_display_nbg1();
}

void                            jo_vdp2_fill_bitmap_nbg1_circle(const int x, const int y, const int radius, const jo_color color)
{
    jo_vdp2_draw_circle(x, y, radius, color, false, true);
}

void                            jo_vdp2_fill_bitmap_nbg1_rect(const int x, const int y, const int width, const int height,
                                                              const jo_color color)
{
    jo_color                    *row;
    unsigned int                *pair;
    unsigned int                pixels;
    unsigned int                both;
    int                         left;
    int                         top;
    int                         right;
    int                         bottom;
    int                         count;
    int                         i;

    left = JO_MAX(x, 0);
    top = JO_MAX(y, 0);
    right = JO_MIN(x + width, JO_VDP2_WIDTH);
    bottom = JO_MIN(y + height, JO_VDP2_HEIGHT);
    if (left >= right || top >= bottom || !jo_vdp2_nbg1_bitmap_ready())
        return;
    both = ((unsigned int)color << 16) | color;
    for (; top < bottom; ++top)
    {
        row = __jo_vdp2_nbg1_bitmap + left + top * JO_VDP2_WIDTH;
        count = right - left;
        // (2 pixels per write from a 4 bytes boundary)
        if (((unsigned int)row & 2) != 0)
        {
            *row++ = color;
            --count;
        }
        pair = (unsigned int *)row;
        pixels = (unsigned int)count >> 1;
        for (JO_ZERO(i); i < (int)pixels; ++i)
            pair[i] = both;
        if (count & 1)
            row[count - 1] = color;
    }
    jo_vdp2_display_nbg1();
}

void                            jo_vdp2_clear_bitmap_nbg1(const jo_color color)
{
    unsigned short              back;

    if (!jo_vdp2_nbg1_bitmap_ready())
        return;
    // The whole bitmap (JO_VDP2_WIDTH x JO_VDP2_HEIGHT pixels) is filled by the DMA controller (2 pixels per transfer), but
    // its last pixel: the back screen color is there (see JO_VDP2_RAM_BACK_COLOR)
    back = *(volatile unsigned short *)(JO_VDP2_VRAM_A1 + JO_VDP2_BANK_SIZE - 2);
    jo_dma_fill32(__jo_vdp2_nbg1_bitmap, ((unsigned int)color << 16) | color, JO_VDP2_WIDTH * JO_VDP2_HEIGHT * sizeof(color));
    *(volatile unsigned short *)(JO_VDP2_VRAM_A1 + JO_VDP2_BANK_SIZE - 2) = back;
    jo_vdp2_display_nbg1();
}


/** @brief Configure NBG1 as the 32768 colors bitmap (__jo_vdp2_nbg1_bitmap)
 *  @remarks Nothing is done if the registers already hold this configuration
 *           (the cycle patterns are computed again by every function that changes the screens)
 */
static void                     jo_vdp2_use_nbg1_bitmap(void)
{
    jo_vdp2_screen              *s;

    s = &__jo_vdp2_screens[JO_VDP2_SCREEN_NBG1];
    if (__jo_vdp2_nbg1_bitmap_registers && s->bitmap && s->color == JO_VDP2_COLOR_32768 &&
        s->bitmap_size == JO_VDP2_SIZE && s->bitmap_addr == jo_vdp2_vram_offset(jo_vdp2_nbg1_shown_bitmap()))
        return;
    jo_vdp2_set_bitmap(JO_VDP2_SCREEN_NBG1, JO_VDP2_COLOR_32768, JO_VDP2_SIZE, jo_vdp2_nbg1_shown_bitmap());
    if (__jo_vdp2_nbg1_native)
    {
        __jo_vdp2_nbg1_native = false;
        jo_vdp2_set_zoom(JO_VDP2_SCREEN_NBG1, s->zoom_x, s->zoom_y);
    }
}

/** @brief Layout of the 256 colors NBG1 bitmap: 1024 x 256 pixels, 512 x 512 pixels in the 448 to 512 lines modes */
# define JO_VDP2_NATIVE_BITMAP_SIZE     (__jo_screen.interlace ? 0x06 : 0x0A)

void                            jo_vdp2_set_nbg1_16bits_bitmap(void)
{
    if (!jo_vdp2_nbg1_bitmap_ready())
        return;
    jo_vdp2_use_nbg1_bitmap();
    jo_vdp2_display_nbg1();
}

int                             jo_vdp2_get_nbg1_8bits_bitmap_width(void)
{
    return (__jo_screen.interlace ? 512 : 1024);
}

int                             jo_vdp2_get_nbg1_8bits_bitmap_height(void)
{
    return (__jo_screen.interlace ? 512 : 256);
}

/** @brief Registers of the 256 colors NBG1 bitmap for the current screen mode */
static void                     jo_vdp2_use_nbg1_native_bitmap(void)
{
    jo_vdp2_screen              *s;

    s = &__jo_vdp2_screens[JO_VDP2_SCREEN_NBG1];
    __jo_vdp2_nbg1_native = true;
    jo_vdp2_set_bitmap(JO_VDP2_SCREEN_NBG1, JO_VDP2_COLOR_256, JO_VDP2_NATIVE_BITMAP_SIZE, jo_vdp2_nbg1_shown_bitmap());
    jo_vdp2_set_zoom(JO_VDP2_SCREEN_NBG1, s->zoom_x, s->zoom_y);
}

bool                            jo_vdp2_set_nbg1_8bits_bitmap(const int palette_id)
{
#ifdef JO_DEBUG
    // (-1: the palette of jo_create_palette() with the color RAM full)
    if (__JO_INDEX_IS_WRONG(palette_id, JO_PALETTE_MAX, "palette id"))
        return (false);
#endif
    if (!jo_vdp2_nbg1_bitmap_ready())
        return (false);
    JO_VDP2_SET_BITS(JO_VDP2_BMPNA, JO_VDP2_BMPN_PALETTE_MASK << 8, (palette_id & JO_VDP2_BMPN_PALETTE_MASK) << 8);
    jo_vdp2_use_nbg1_native_bitmap();
    jo_vdp2_display_nbg1();
    return (true);
}

void                            jo_vdp2_clear_bitmap_nbg1_8bits(const unsigned char index)
{
    unsigned short              back;

    if (!__jo_vdp2_nbg1_native)
        return;
    if (__jo_vdp2_nbg1_swapping)
        __jo_vdp2_wait_nbg1_swap();
    back = *(volatile unsigned short *)(JO_VDP2_VRAM_A1 + JO_VDP2_BANK_SIZE - 2);
    jo_dma_fill32(__jo_vdp2_nbg1_bitmap, index * 0x01010101u, JO_VDP2_WIDTH * JO_VDP2_HEIGHT * sizeof(jo_color));
    *(volatile unsigned short *)(JO_VDP2_VRAM_A1 + JO_VDP2_BANK_SIZE - 2) = back;
}

void                            jo_vdp2_put_pixel_bitmap_nbg1_8bits(const int x, const int y, const unsigned char index)
{
    if (!__jo_vdp2_nbg1_native || (unsigned int)x >= (unsigned int)jo_vdp2_get_nbg1_8bits_bitmap_width() ||
        (unsigned int)y >= (unsigned int)jo_vdp2_get_nbg1_8bits_bitmap_height())
        return;
    if (__jo_vdp2_nbg1_swapping)
        __jo_vdp2_wait_nbg1_swap();
    ((volatile unsigned char *)__jo_vdp2_nbg1_bitmap)[y * jo_vdp2_get_nbg1_8bits_bitmap_width() + x] = index;
}

void                            jo_vdp2_draw_bitmap_nbg1_8bits_image(const jo_img_8bits * const img, const int x, const int y)
{
    volatile unsigned char      *dst;
    const unsigned char         *src;
    int                         width;
    int                         w;
    int                         h;
    int                         i;
    int                         j;

    if (!__jo_vdp2_nbg1_native || x < 0 || y < 0)
        return;
    if (__jo_vdp2_nbg1_swapping)
        __jo_vdp2_wait_nbg1_swap();
    width = jo_vdp2_get_nbg1_8bits_bitmap_width();
    w = JO_MIN(img->width, width - x);
    h = JO_MIN(img->height, jo_vdp2_get_nbg1_8bits_bitmap_height() - y);
    for (JO_ZERO(j); j < h; ++j)
    {
        dst = (volatile unsigned char *)__jo_vdp2_nbg1_bitmap + (y + j) * width + x;
        src = img->data + j * img->width;
        for (JO_ZERO(i); i < w; ++i)
            dst[i] = src[i];
    }
}

void                            jo_vdp2_draw_bitmap_nbg1_8bits_line(const int x0, const int y0, const int x1, const int y1, const unsigned char index)
{
    if (!__jo_vdp2_nbg1_native)
        return;
    if (__jo_vdp2_nbg1_swapping)
        __jo_vdp2_wait_nbg1_swap();
    jo_vdp2_draw_line(__jo_vdp2_nbg1_bitmap, jo_vdp2_get_nbg1_8bits_bitmap_width(), jo_vdp2_get_nbg1_8bits_bitmap_height(), x0, y0, x1, y1, index, true);
}

void                            jo_vdp2_fill_bitmap_nbg1_8bits_rect(const int x, const int y, const int width, const int height, const unsigned char index)
{
    const int                   line = jo_vdp2_get_nbg1_8bits_bitmap_width();
    const int                   left = JO_MAX(x, 0);
    const int                   right = JO_MIN(x + width, line);
    const int                   bottom = JO_MIN(y + height, jo_vdp2_get_nbg1_8bits_bitmap_height());
    const unsigned int          four = index * 0x01010101u;
    unsigned char               *pixel;
    int                         top;
    int                         count;

    if (!__jo_vdp2_nbg1_native || left >= right)
        return;
    if (__jo_vdp2_nbg1_swapping)
        __jo_vdp2_wait_nbg1_swap();
    for (top = JO_MAX(y, 0); top < bottom; ++top)
    {
        pixel = (unsigned char *)__jo_vdp2_nbg1_bitmap + top * line + left;
        // (4 pixels per write from a 4 bytes boundary)
        for (count = right - left; count > 0 && ((unsigned int)(__SIZE_TYPE__)pixel & (sizeof(four) - 1)) != 0; --count)
            *pixel++ = index;
        for (; count >= (int)sizeof(four); count -= (int)sizeof(four), pixel += sizeof(four))
            *(unsigned int *)pixel = four;
        for (; count > 0; --count)
            *pixel++ = index;
    }
}

void                            jo_vdp2_draw_bitmap_nbg1_8bits_rect(const int x, const int y, const int width, const int height, const unsigned char index)
{
    if (width <= 0 || height <= 0)
        return;
    jo_vdp2_fill_bitmap_nbg1_8bits_rect(x, y, width, 1, index);
    jo_vdp2_fill_bitmap_nbg1_8bits_rect(x, y + height - 1, width, 1, index);
    jo_vdp2_fill_bitmap_nbg1_8bits_rect(x, y, 1, height, index);
    jo_vdp2_fill_bitmap_nbg1_8bits_rect(x + width - 1, y, 1, height, index);
}

void                            jo_vdp2_draw_bitmap_nbg1_8bits_circle(const int x, const int y, const int radius, const unsigned char index)
{
    jo_vdp2_draw_circle(x, y, radius, index, true, false);
}

void                            jo_vdp2_fill_bitmap_nbg1_8bits_circle(const int x, const int y, const int radius, const unsigned char index)
{
    jo_vdp2_draw_circle(x, y, radius, index, true, true);
}

bool                            __jo_vdp2_reserve_nbg1_bitmap(void)
{
    unsigned short              back;

    if (__jo_vdp2_nbg1_bitmap_reserved)
        return (true);
    // The bitmap replaces the 8 bits image of NBG1 (see jo_vdp2_set_nbg1_8bits_image())
    if (nbg1_cell != JO_NULL)
    {
        jo_vdp2_free(nbg1_cell);
        nbg1_cell = JO_NULL;
    }
    if (nbg1_map != JO_NULL)
    {
        jo_vdp2_free(nbg1_map);
        nbg1_map = JO_NULL;
    }
    // At the start of the bank A0 (as when jo_core_init() allocated it: the drawing functions write there).
    // Checked before the allocation: it is also used by the error screen, so it must not raise an error itself
    if (!__jo_vdp2_a0_start_is_free(JO_VDP2_WIDTH * JO_VDP2_HEIGHT * sizeof(*__jo_vdp2_nbg1_bitmap)))
        return (false);
    __jo_vdp2_nbg1_bitmap = jo_vdp2_malloc(JO_VDP2_RAM_BITMAP_NBG1, JO_VDP2_WIDTH * JO_VDP2_HEIGHT * sizeof(*__jo_vdp2_nbg1_bitmap));
    if (__jo_vdp2_nbg1_bitmap == JO_NULL)
        return (false);
    __jo_vdp2_nbg1_bitmap_reserved = true;
    // Transparent, as the VRAM at the start (the bank may have held the cells of a screen freed since), but the back screen
    // color in the last pixel
    back = *(volatile unsigned short *)(JO_VDP2_VRAM_A1 + JO_VDP2_BANK_SIZE - 2);
    jo_dma_fill32((void *)JO_VDP2_VRAM_A0, 0, JO_VDP2_WIDTH * JO_VDP2_HEIGHT * sizeof(*__jo_vdp2_nbg1_bitmap));
    *(volatile unsigned short *)(JO_VDP2_VRAM_A1 + JO_VDP2_BANK_SIZE - 2) = back;
    jo_vdp2_set_bitmap(JO_VDP2_SCREEN_NBG1, JO_VDP2_COLOR_32768, JO_VDP2_SIZE, __jo_vdp2_nbg1_bitmap);
    JO_ADD_FLAG(screen_flags, JO_NBG1_SCREEN);
    jo_vdp2_set_displayed_screens(screen_flags);
    return (true);
}

/** @brief The NBG1 bitmap before a drawing in it (see __jo_vdp2_reserve_nbg1_bitmap())
 *  @return false if it can't be allocated
 */
static bool                     jo_vdp2_nbg1_bitmap_ready(void)
{
    if (__jo_vdp2_reserve_nbg1_bitmap())
    {
        if (__jo_vdp2_nbg1_swapping)
            __jo_vdp2_wait_nbg1_swap();
        return (true);
    }
#ifdef JO_DEBUG
    jo_core_error("NBG1 bitmap: VDP2 bank A0 is used");
#endif
    return (false);
}

bool                            jo_vdp2_enable_nbg1_double_buffer(void)
{
    jo_color                    *page;

    if (nbg1_pages[1] != JO_NULL)
        return (true);
    if (!jo_vdp2_nbg1_bitmap_ready() || (page = (jo_color *)__jo_vdp2_malloc_b_banks()) == JO_NULL)
        return (false);
    jo_dma_fill32(page, 0, JO_VDP2_WIDTH * JO_VDP2_HEIGHT * sizeof(jo_color));
    nbg1_pages[0] = __jo_vdp2_nbg1_bitmap;
    nbg1_pages[1] = page;
    nbg1_shown_page = 0;
    __jo_vdp2_nbg1_bitmap = page;
    jo_vdp2_update_cycle_patterns();
    return (true);
}

void                            jo_vdp2_disable_nbg1_double_buffer(void)
{
    jo_vdp2_screen              *s;
    volatile unsigned int       *dst;
    const volatile unsigned int *src;
    jo_color                    *page;
    unsigned int                i;

    if (nbg1_pages[1] == JO_NULL)
        return;
    __jo_vdp2_wait_nbg1_swap();
    __jo_vdp2_nbg1_swapping = false;
    // The image displayed stays: in A0 and A1 (but the last pixel, the back screen color, see JO_VDP2_RAM_BACK_COLOR)
    if (nbg1_shown_page == 1)
    {
        dst = (volatile unsigned int *)nbg1_pages[0];
        src = (const volatile unsigned int *)nbg1_pages[1];
        for (JO_ZERO(i); i < (JO_VDP2_WIDTH * JO_VDP2_HEIGHT) / 2 - 1; ++i)
            dst[i] = src[i];
        ((volatile jo_color *)dst)[JO_VDP2_WIDTH * JO_VDP2_HEIGHT - 2] = ((const volatile jo_color *)src)[JO_VDP2_WIDTH * JO_VDP2_HEIGHT - 2];
    }
    page = nbg1_pages[1];
    __jo_vdp2_nbg1_bitmap = nbg1_pages[0];
    nbg1_pages[0] = JO_NULL;
    nbg1_pages[1] = JO_NULL;
    nbg1_shown_page = 0;
    s = &__jo_vdp2_screens[JO_VDP2_SCREEN_NBG1];
    jo_vdp2_set_bitmap(JO_VDP2_SCREEN_NBG1, s->color, s->bitmap_size, __jo_vdp2_nbg1_bitmap);
    jo_vdp2_free(page);
    jo_vdp2_free((unsigned char *)page + JO_VDP2_BANK_SIZE);
}

void                            jo_vdp2_swap_nbg1_bitmap(void)
{
    unsigned int                sr;

    if (nbg1_pages[1] == JO_NULL || !__jo_vdp2_wait_nbg1_swap())
        return;
    sr = __jo_core_disable_interrupts();
    nbg1_swap_in_frame = jo_vdp2_in_frame(sr);
    nbg1_swap_tag = __jo_vdp1_frame_tag();
    // The next drawings: in the bitmap displayed until the swap
    __jo_vdp2_nbg1_bitmap = nbg1_pages[nbg1_shown_page];
    __jo_vdp2_nbg1_swapping = true;
    __jo_core_restore_interrupts(sr);
}

bool                            jo_vdp2_nbg1_swap_pending(void)
{
    return (__jo_vdp2_nbg1_swapping);
}

unsigned int                    jo_vdp2_get_nbg1_swap_vblank(void)
{
    return (nbg1_swap_vblank);
}

bool                            __jo_vdp2_wait_nbg1_swap(void)
{
#ifdef JO_DEBUG
    static bool                 reported = false;
#endif
    unsigned int                sr;

    if (!__jo_vdp2_nbg1_swapping)
        return (true);
    sr = __jo_core_disable_interrupts();
    __jo_core_restore_interrupts(sr);
    // In the frame of the swap (its image is not given to the VDP1 yet) or in an interrupt handler: it would never end
    if ((nbg1_swap_in_frame && jo_vdp2_in_frame(sr) && nbg1_swap_tag == __jo_vdp1_frame_tag()) ||
        (sr & JO_SH2_SR_INTERRUPT_MASK) != 0)
    {
#ifdef JO_DEBUG
        if (!reported)
        {
            reported = true;
            jo_core_error("NBG1 drawn after jo_vdp2_swap_nbg1_bitmap() in the same frame");
        }
#endif
        return (false);
    }
    while (__jo_vdp2_nbg1_swapping)
        JO_HARDWARE_WAIT();
    return (true);
}

void                            *__jo_vdp2_nbg1_draw_address(void * const p)
{
    unsigned int                offset;

    if (nbg1_pages[1] == JO_NULL)
        return (p);
    offset = (unsigned int)p - (unsigned int)nbg1_pages[0];
    if (offset >= JO_VDP2_WIDTH * JO_VDP2_HEIGHT * sizeof(jo_color))
    {
        offset = (unsigned int)p - (unsigned int)nbg1_pages[1];
        if (offset >= JO_VDP2_WIDTH * JO_VDP2_HEIGHT * sizeof(jo_color))
            return (p);
    }
    if (__jo_vdp2_nbg1_swapping)
        __jo_vdp2_wait_nbg1_swap();
    return ((unsigned char *)__jo_vdp2_nbg1_bitmap + offset);
}

void                            *__jo_vdp2_set_rgb_bitmap(const jo_scroll_screen screen, const unsigned int rows)
{
    void                        *bitmap;
    int                         n;

    if (screen == JO_NBG1_SCREEN)
    {
        // NBG1 shows an image (its cells), or the double buffer of its bitmap: it is used
        if (nbg1_cell != JO_NULL || nbg1_map != JO_NULL || nbg1_pages[1] != JO_NULL)
            return (JO_NULL);
        // Its bitmap (A0 and A1) if the start of A0 is free
        if (__jo_vdp2_reserve_nbg1_bitmap())
        {
            jo_vdp2_use_nbg1_bitmap();
            jo_dma_fill32(__jo_vdp2_nbg1_bitmap, 0, rows * JO_VDP2_WIDTH * sizeof(jo_color));
            jo_vdp2_display_nbg1();
            return (__jo_vdp2_nbg1_bitmap);
        }
        n = JO_VDP2_SCREEN_NBG1;
    }
    else if (screen == JO_NBG0_SCREEN)
    {
#ifndef JO_COMPILE_WITH_PRINTF_SUPPORT
        // NBG0 shows an image: it is used (with the text of jo_printf(): the text is hidden, given back by
        // __jo_vdp2_free_rgb_bitmap())
        if (nbg0_cell != JO_NULL || nbg0_map != JO_NULL)
            return (JO_NULL);
#endif
        n = JO_VDP2_SCREEN_NBG0;
    }
    else
        return (JO_NULL);
    // A bank of its own, after the blocks already allocated: the rows used only (the lines of a bitmap of 512 x 256 below
    // them are not displayed: the other blocks after it)
    if ((bitmap = __jo_vdp2_malloc_bank(rows * JO_VDP2_WIDTH * sizeof(jo_color))) == JO_NULL)
        return (JO_NULL);
    jo_dma_fill32(bitmap, 0, rows * JO_VDP2_WIDTH * sizeof(jo_color));
    jo_vdp2_set_bitmap(n, JO_VDP2_COLOR_32768, JO_VDP2_SIZE, bitmap);
    if (n == JO_VDP2_SCREEN_NBG1)
        // (not the bitmap of the drawing functions of NBG1: they set their registers again)
        __jo_vdp2_nbg1_bitmap_registers = false;
    JO_ADD_FLAG(screen_flags, screen);
    jo_vdp2_set_displayed_screens(screen_flags);
    return (bitmap);
}

void                            __jo_vdp2_free_rgb_bitmap(const jo_scroll_screen screen, void * const bitmap)
{
    if (bitmap == JO_NULL)
        return;
    // The bitmap of NBG1 stays (the drawing functions of NBG1 use it), transparent: else it shows the last image of the
    // transparency layer at the scale 1 (a small copy of it in a corner of the screen)
    if (screen == JO_NBG1_SCREEN && bitmap == (void *)__jo_vdp2_nbg1_bitmap)
    {
        jo_vdp2_clear_bitmap_nbg1(0);
        return;
    }
    jo_vdp2_free(bitmap);
#ifdef JO_COMPILE_WITH_PRINTF_SUPPORT
    if (screen == JO_NBG0_SCREEN)
    {
        // The text of jo_printf() again (empty)
        jo_vdp2_init_printf_font();
        return;
    }
#endif
    JO_REMOVE_FLAG(screen_flags, screen);
    jo_vdp2_set_displayed_screens(screen_flags);
}

/** @brief Display NBG1 (nothing is done if it is already displayed) */
static void                     jo_vdp2_display_nbg1(void)
{
    JO_ADD_FLAG(screen_flags, JO_NBG1_SCREEN);
    if ((screen_flags & JO_VDP2_BGON_DISPLAY_MASK) != __jo_vdp2_displayed_screens)
        jo_vdp2_set_displayed_screens(screen_flags);
}

/** @brief Prepare the NBG1 bitmap for a direct access
 *  @return NBG1 bitmap (JO_VDP2_WIDTH x JO_VDP2_HEIGHT pixels)
 *  @remarks Called for each tile when a map is drawn in the NBG1 bitmap: the screen is not configured again if not needed
 */
static jo_color                 *jo_vdp2_get_nbg1_bitmap(void)
{
    __jo_switch_to_bitmap_mode();
    if (!jo_vdp2_nbg1_bitmap_ready())
        return (JO_NULL);
    jo_vdp2_use_nbg1_bitmap();
    jo_vdp2_display_nbg1();
    return (__jo_vdp2_nbg1_bitmap);
}

/** @brief Copy a line in the NBG1 bitmap (the line wraps around the right border)
 *  @param row First pixel of the bitmap row
 *  @param x Horizontal position (any value, wrapped around JO_VDP2_WIDTH)
 *  @param src Pixels (JO_NULL to fill with color)
 *  @param color Fill color (if src is JO_NULL)
 *  @param len Pixel count (<= JO_VDP2_WIDTH)
 */
static void                     jo_vdp2_nbg1_bitmap_line(jo_color *row, int x, const jo_color *src, const jo_color color, int len)
{
    register int                i;
    int                         part;

    x &= (JO_VDP2_WIDTH - 1);
    while (len > 0)
    {
        part = JO_MIN(len, JO_VDP2_WIDTH - x);
        if (src != JO_NULL)
        {
            jo_memcpy(row + x, src, part * sizeof(*src));
            src += part;
        }
        else
            for (JO_ZERO(i); i < part; ++i)
                row[x + i] = color;
        len -= part;
        JO_ZERO(x);
    }
}

void                            __jo_vdp2_nbg1_bitmap_fill(const int x, const int y, int width, int height, const jo_color color)
{
    jo_color                    *bitmap;
    register int                i;

    bitmap = jo_vdp2_get_nbg1_bitmap();
    if (bitmap == JO_NULL)
        return;
    width = JO_MIN(width, JO_VDP2_WIDTH);
    height = JO_MIN(height, JO_VDP2_HEIGHT);
    for (JO_ZERO(i); i < height; ++i)
        jo_vdp2_nbg1_bitmap_line(bitmap + ((y + i) & (JO_VDP2_HEIGHT - 1)) * JO_VDP2_WIDTH, x, JO_NULL, color, width);
}

void                            __jo_vdp2_nbg1_bitmap_blit(const jo_img * const img, const int src_x, const int src_y, int width, int height, const int x, const int y)
{
    jo_color                    *bitmap;
    register int                i;

    if (img->data == JO_NULL)
    {
#ifdef JO_DEBUG
        jo_core_error("img->data is null");
#endif
        return ;
    }
    bitmap = jo_vdp2_get_nbg1_bitmap();
    if (bitmap == JO_NULL)
        return;
    width = JO_MIN(width, JO_VDP2_WIDTH);
    height = JO_MIN(height, JO_VDP2_HEIGHT);
    for (JO_ZERO(i); i < height; ++i)
        jo_vdp2_nbg1_bitmap_line(bitmap + ((y + i) & (JO_VDP2_HEIGHT - 1)) * JO_VDP2_WIDTH, x,
                                 img->data + (src_y + i) * img->width + src_x, 0, width);
}

void			                jo_vdp2_set_nbg1_8bits_image(jo_img_8bits *img, int palette_id, bool vertical_flip)
{
#ifdef JO_DEBUG
    // (-1: the palette of jo_create_palette() with the color RAM full)
    if (__JO_INDEX_IS_WRONG(palette_id, JO_PALETTE_MAX, "palette id"))
        return;
#endif
    jo_vdp2_set_nbg1_8bits_image_repeat(img, palette_id, vertical_flip, true);
}

/** @brief The first empty cell (all its pixels transparent) of an image in VRAM
 *  @param cell Cells of the image
 *  @param count Number of cells
 *  @return Index of the cell, -1 if there is none
 */
static int                      jo_vdp2_find_empty_cell(const unsigned char *cell, const int count)
{
    const unsigned int          *p;
    register int                k;
    register int                i;

    for (JO_ZERO(k); k < count; ++k)
    {
        p = (const unsigned int *)(cell + k * CELL_SIZE);
        for (JO_ZERO(i); i < CELL_SIZE / 4 && p[i] == 0; ++i)
            ;
        if (i == CELL_SIZE / 4)
            return (k);
    }
    return (-1);
}

void			                jo_vdp2_set_nbg1_8bits_image_repeat(jo_img_8bits *img, int palette_id, bool vertical_flip, bool repeat)
{
    unsigned int                size;

#ifdef JO_DEBUG
    // (-1: the palette of jo_create_palette() with the color RAM full)
    if (__JO_INDEX_IS_WRONG(palette_id, JO_PALETTE_MAX, "palette id"))
        return;
#endif
    __jo_switch_to_8bits_mode();
    if (nbg1_cell != JO_NULL)
    {
        jo_vdp2_free(nbg1_cell);
        nbg1_cell = JO_NULL;
    }
    jo_vdp2_set_plane_size(JO_VDP2_SCREEN_NBG1, 0);
    jo_vdp2_set_character_mode(JO_VDP2_SCREEN_NBG1, JO_VDP2_COLOR_256, 0);
    if (nbg1_map == JO_NULL)
        nbg1_map = (unsigned short *)jo_vdp2_malloc(JO_VDP2_RAM_MAP_NBG1, JO_VDP2_MAP_SIZE);
    jo_vdp2_set_map(JO_VDP2_SCREEN_NBG1, nbg1_map);
    size = img->width * img->height;
    nbg1_cell = (unsigned char *)jo_vdp2_malloc(JO_VDP2_RAM_CELL_NBG1, size);
    if (nbg1_map == JO_NULL || nbg1_cell == JO_NULL)
        return ;
    jo_vdp2_set_cell(JO_VDP2_SCREEN_NBG1, nbg1_cell, JO_VDP2_PATTERN_1WORD | JO_VDP2_PATTERN_12BIT);
    jo_img_to_vdp2_cells(img, vertical_flip, nbg1_cell);
    // (without repeat: an empty cell of the image out of the image)
    __jo_create_map_blank(img->width, img->height, nbg1_map, palette_id, JO_VDP2_CELL_TO_MAP_OFFSET(nbg1_cell),
                          repeat ? -1 : jo_vdp2_find_empty_cell(nbg1_cell, (int)(size / CELL_SIZE)), CELL_CHARACTERS_256);
    JO_ADD_FLAG(screen_flags, JO_NBG1_SCREEN);
    jo_vdp2_set_displayed_screens(screen_flags);
}


void			                jo_vdp2_set_nbg1_image(const jo_img *const img, short left, short top)
{
    register int                y;
    int                         right;
    int                         len;
    int                         height;
    register jo_color           *vram_ptr;
    register jo_color           *img_ptr;

    if (left >= JO_VDP2_WIDTH || left <= -img->width)
        return ;
    if (top >= JO_VDP2_HEIGHT || top <= -img->height)
        return;
    __jo_switch_to_bitmap_mode();
    if (!jo_vdp2_nbg1_bitmap_ready())
        return;
    jo_vdp2_use_nbg1_bitmap();
    if (img->data == JO_NULL)
        return ;
    img_ptr = img->data;
    JO_ZERO(y);
    if (top != 0)
    {
        if (top < 0)
        {
            y = -top;
            img_ptr += img->width * y;
            JO_ZERO(top);
        }
        vram_ptr = __jo_vdp2_nbg1_bitmap + (JO_VDP2_WIDTH * top);
    }
    else
        vram_ptr = __jo_vdp2_nbg1_bitmap;
    // Last image row + 1 (clipped to the bottom of the bitmap)
    height = JO_MIN(img->height, y + JO_VDP2_HEIGHT - top);
    for (; y < height; ++y)
    {
        // (clipped to the width of the bitmap: an image wider than it wrote the next rows, then the bank B0)
        if (left > 0)
        {
            right = left + img->width;
            len = right > JO_VDP2_WIDTH ? JO_VDP2_WIDTH - left : img->width;
            if (len > 0)
                jo_dma_copy(img_ptr, vram_ptr + left, len * sizeof(*img_ptr));
            vram_ptr += JO_VDP2_WIDTH;
        }
        else if (left < 0)
        {
            len = JO_MIN(img->width + left, JO_VDP2_WIDTH);
            if (len > 0)
                jo_dma_copy(img_ptr - left, vram_ptr, len * sizeof(*img_ptr));
            vram_ptr += JO_VDP2_WIDTH;
        }
        else
        {
            jo_dma_copy(img_ptr, vram_ptr, JO_MIN(img->width, JO_VDP2_WIDTH) * sizeof(*img_ptr));
            vram_ptr += JO_VDP2_WIDTH;
        }
        img_ptr += img->width;
    }
    jo_vdp2_display_nbg1();
}


void                            jo_vdp2_disable_nbg1_line_scroll(void)
{
    bool                        was;

    // The VDP2 must stop reading the table before it is freed (the registers: written now, not at the next VBLANK)
    was = jo_vdp2_now_begin();
    JO_VDP2_SET_BITS(JO_VDP2_SCRCTL, JO_VDP2_SCRCTL_NBG0_MASK << JO_VDP2_SCRCTL_NBG1_SHIFT, 0);
    jo_vdp2_now_end(was);
    if (nbg1_scroll_table != JO_NULL)
    {
        jo_vdp2_free(nbg1_scroll_table);
        nbg1_scroll_table = JO_NULL;
    }
    if (nbg1_frame_tables != JO_NULL)
    {
        jo_vdp2_free(nbg1_frame_tables);
        nbg1_frame_tables = JO_NULL;
    }
}

void                            jo_vdp2_compute_nbg1_line_scroll(unsigned short offset)
{
    if (nbg1_scroll_table == JO_NULL)
    {
#ifdef JO_DEBUG
        jo_core_error("Call jo_vdp2_enable_nbg1_line_scroll() first");
#endif
        return ;
    }
    jo_vdp2_set_line_scroll_table(JO_VDP2_SCREEN_NBG1, nbg1_scroll_table + offset);
}

int                             *jo_vdp2_enable_nbg1_line_scroll_xy(void)
{
    if (nbg1_scroll_table != JO_NULL)
        jo_vdp2_disable_nbg1_line_scroll();
    nbg1_scroll_table = jo_vdp2_malloc(JO_VDP2_RAM_LINE_SCROLL, JO_NBG1_SCROLL_XY_TABLE_LINES * 2 * sizeof(int));
    if (nbg1_scroll_table == JO_NULL)
        return (JO_NULL);
    jo_memset(nbg1_scroll_table, 0, JO_NBG1_SCROLL_XY_TABLE_LINES * 2 * sizeof(int));
    JO_VDP2_SET_BITS(JO_VDP2_SCRCTL, JO_VDP2_SCRCTL_NBG0_MASK << JO_VDP2_SCRCTL_NBG1_SHIFT,
                     (JO_VDP2_LINE_SCROLL_HORIZONTAL | JO_VDP2_LINE_SCROLL_VERTICAL) << JO_VDP2_SCRCTL_NBG1_SHIFT);
    jo_vdp2_set_line_scroll_table(JO_VDP2_SCREEN_NBG1, nbg1_scroll_table);
    jo_vdp2_update_cycle_patterns();
    return (nbg1_scroll_table);
}

int                             *jo_vdp2_next_nbg1_line_scroll_xy(void)
{
    int                         *table;

    if (nbg1_scroll_table == JO_NULL)
    {
#ifdef JO_DEBUG
        jo_core_error("Call jo_vdp2_enable_nbg1_line_scroll_xy() first");
#endif
        return (JO_NULL);
    }
    if (nbg1_frame_tables == JO_NULL)
    {
        nbg1_frame_tables = jo_vdp2_malloc(JO_VDP2_RAM_LINE_SCROLL,
                                           JO_NBG1_SCROLL_XY_FRAME_TABLES * JO_NBG1_SCROLL_XY_TABLE_LINES * 2 * sizeof(int));
        if (nbg1_frame_tables == JO_NULL)
            return (JO_NULL);
        JO_ZERO(nbg1_frame_table);
    }
    if (++nbg1_frame_table >= JO_NBG1_SCROLL_XY_FRAME_TABLES)
        JO_ZERO(nbg1_frame_table);
    table = nbg1_frame_tables + nbg1_frame_table * JO_NBG1_SCROLL_XY_TABLE_LINES * 2;
    jo_vdp2_set_line_scroll_table(JO_VDP2_SCREEN_NBG1, table);
    return (table);
}

bool                            jo_vdp2_set_nbg1_line_scroll_bands(const jo_line_scroll_band * const bands, const int count, const int x, const int y)
{
    int                         *table;
    int                         band;
    int                         line;
    int                         left;
    jo_fixed                    speed;
    jo_fixed                    step;

#ifdef JO_DEBUG
    if (bands == JO_NULL && count > 0)
    {
        jo_core_error("bands is null");
        return (false);
    }
#endif
    if ((table = jo_vdp2_next_nbg1_line_scroll_xy()) == JO_NULL)
        return (false);
    line = 0;
    speed = 0;
    for (band = 0; band < count && line < JO_NBG1_SCROLL_XY_TABLE_LINES; ++band)
    {
        speed = bands[band].top_speed;
        step = bands[band].lines > 0 ? (bands[band].bottom_speed - speed) / bands[band].lines : 0;
        for (left = bands[band].lines; left > 0 && line < JO_NBG1_SCROLL_XY_TABLE_LINES; --left, ++line, speed += step)
        {
            table[JO_MULT_BY_2(line)] = x * speed;
            table[JO_MULT_BY_2(line) + 1] = jo_int2fixed(line) + y * speed;
        }
        speed = bands[band].bottom_speed;
    }
    for (; line < JO_NBG1_SCROLL_XY_TABLE_LINES; ++line)
    {
        table[JO_MULT_BY_2(line)] = x * speed;
        table[JO_MULT_BY_2(line) + 1] = jo_int2fixed(line) + y * speed;
    }
    return (true);
}

int                             *jo_vdp2_enable_nbg1_line_scroll(void)
{
    // (the 256 colors bitmap of the screen (jo_vdp2_set_nbg1_8bits_bitmap()) fills the banks A0 and A1: kept, the table in
    // the bank B1. Before, the bitmap was freed and the table put at its start: its first lines showed the table)
    if (!__jo_vdp2_nbg1_native)
        __jo_switch_to_8bits_mode();
    if (nbg1_scroll_table == JO_NULL)
        nbg1_scroll_table = jo_vdp2_malloc(__jo_vdp2_nbg1_native ? JO_VDP2_RAM_USER : JO_VDP2_RAM_LINE_SCROLL,
                                           JO_NBG1_SCROLL_TABLE_SIZE * sizeof(int));
    if (nbg1_scroll_table == JO_NULL)
        return (JO_NULL);
    JO_VDP2_SET_BITS(JO_VDP2_SCRCTL, JO_VDP2_SCRCTL_NBG0_MASK << JO_VDP2_SCRCTL_NBG1_SHIFT, JO_VDP2_LINE_SCROLL_HORIZONTAL << JO_VDP2_SCRCTL_NBG1_SHIFT);
    jo_vdp2_set_line_scroll_table(JO_VDP2_SCREEN_NBG1, nbg1_scroll_table);
    return (nbg1_scroll_table);
}

int                             *jo_vdp2_enable_nbg1_vertical_cell_scroll(void)
{
    unsigned int                offset;

    if (nbg1_vertical_cell_scroll_table == JO_NULL)
    {
        nbg1_vertical_cell_scroll_table = jo_vdp2_malloc(JO_VDP2_RAM_LINE_SCROLL, JO_NBG1_VERTICAL_CELL_SCROLL_TABLE_SIZE * sizeof(int));
        if (nbg1_vertical_cell_scroll_table == JO_NULL)
            return (JO_NULL);
        jo_memset(nbg1_vertical_cell_scroll_table, 0, JO_NBG1_VERTICAL_CELL_SCROLL_TABLE_SIZE * sizeof(int));
    }
    // (the same format as the line scroll table address)
    offset = jo_vdp2_vram_offset(nbg1_vertical_cell_scroll_table) >> 1;
    JO_VDP2_SET(JO_VDP2_VCSTAU, (offset >> 16) & 0x7);
    JO_VDP2_SET(JO_VDP2_VCSTAL, offset & JO_VDP2_TABLE_ADDRESS_LOW_MASK);
    jo_vdp2_update_cycle_patterns();
    return (nbg1_vertical_cell_scroll_table);
}

void                            jo_vdp2_disable_nbg1_vertical_cell_scroll(void)
{
    void                        *table;
    bool                        was;

    if (nbg1_vertical_cell_scroll_table == JO_NULL)
        return;
    // (the effect and its slot are removed, written now: the VDP2 stops reading the table before it is freed)
    table = nbg1_vertical_cell_scroll_table;
    nbg1_vertical_cell_scroll_table = JO_NULL;
    was = jo_vdp2_now_begin();
    jo_vdp2_update_cycle_patterns();
    jo_vdp2_now_end(was);
    jo_vdp2_free(table);
}


/** @brief The map of a screen in the bank of its cells: in the bank B1 full of the accesses of NBG0 and NBG2, the map of
 *  NBG3 had no access slot (NBG3 not displayed) while its cells were in B0 (see jo_vdp2_malloc())
 *  @param map The map of the screen (JO_NULL: none yet)
 *  @param usage JO_VDP2_RAM_MAP_NBG2 or JO_VDP2_RAM_MAP_NBG3
 *  @param cell The cells of the screen
 *  @return The map (moved if it was in another bank), JO_NULL if the memory is full
 */
static unsigned short           *jo_vdp2_map_near_cells(unsigned short *map, const jo_vdp2_ram_usage usage, const void * const cell)
{
    if (map != JO_NULL && cell != JO_NULL &&
        jo_vdp2_bank_of(jo_vdp2_vram_offset(map)) != jo_vdp2_bank_of(jo_vdp2_vram_offset(cell)))
    {
        jo_vdp2_free(map);
        map = JO_NULL;
    }
    if (map == JO_NULL)
        map = (unsigned short *)__jo_vdp2_malloc_near(usage, JO_VDP2_MAP_SIZE, cell);
    return (map);
}

/** @brief A 256 colors image in the cells of NBG2 or NBG3 (its map near them)
 *  @param n JO_VDP2_SCREEN_NBG2 or JO_VDP2_SCREEN_NBG3
 *  @param map_usage Its map usage (JO_VDP2_RAM_MAP_NBGx)
 *  @param cell_usage Its cell usage (JO_VDP2_RAM_CELL_NBGx)
 *  @param map Its map (allocated)
 *  @param cell Its cells (allocated again)
 */
static void                     jo_vdp2_set_8bits_cells(const int n, const jo_vdp2_ram_usage map_usage, const jo_vdp2_ram_usage cell_usage,
                                                        unsigned short ** const map, unsigned char ** const cell,
                                                        jo_img_8bits * const img, const bool vertical_flip)
{
    if (*cell != JO_NULL)
    {
        jo_vdp2_free(*cell);
        *cell = JO_NULL;
    }
    jo_vdp2_set_plane_size(n, 0);
    jo_vdp2_set_character_mode(n, JO_VDP2_COLOR_256, 0);
    if (*map == JO_NULL)
        *map = (unsigned short *)jo_vdp2_malloc(map_usage, JO_VDP2_MAP_SIZE);
    *cell = (unsigned char *)jo_vdp2_malloc(cell_usage, img->width * img->height);
    *map = jo_vdp2_map_near_cells(*map, map_usage, *cell);
    jo_vdp2_set_map(n, *map);
    if (*map == JO_NULL || *cell == JO_NULL)
        return ;
    jo_vdp2_set_cell(n, *cell, JO_VDP2_PATTERN_1WORD | JO_VDP2_PATTERN_12BIT);
    jo_img_to_vdp2_cells(img, vertical_flip, *cell);
}

/** @brief An image in NBG2 or NBG3 (its cells and its map), shown if enabled */
static void                     jo_vdp2_set_8bits_image_screen(const int n, const jo_vdp2_ram_usage map_usage,
                                                               const jo_vdp2_ram_usage cell_usage, unsigned short ** const map,
                                                               unsigned char ** const cell, const unsigned int screen,
                                                               jo_img_8bits * const img, const int palette_id, const bool vertical_flip,
                                                               const bool enabled)
{
#ifdef JO_DEBUG
    // (-1: the palette of jo_create_palette() with the color RAM full)
    if (__JO_INDEX_IS_WRONG(palette_id, JO_PALETTE_MAX, "palette id"))
        return;
#endif
    jo_vdp2_set_8bits_cells(n, map_usage, cell_usage, map, cell, img, vertical_flip);
	__jo_create_map(img, *map, palette_id, JO_VDP2_CELL_TO_MAP_OFFSET(*cell));
	if (enabled)
    {
        JO_ADD_FLAG(screen_flags, screen);
        jo_vdp2_set_displayed_screens(screen_flags);
    }
}

void			                __jo_set_nbg2_8bits_image(jo_img_8bits *img, bool vertical_flip)
{
    jo_vdp2_set_8bits_cells(JO_VDP2_SCREEN_NBG2, JO_VDP2_RAM_MAP_NBG2, JO_VDP2_RAM_CELL_NBG2, &nbg2_map, &nbg2_cell, img, vertical_flip);
}

void			                jo_vdp2_set_nbg2_8bits_image(jo_img_8bits *img, int palette_id, bool vertical_flip, bool enabled)
{
    jo_vdp2_set_8bits_image_screen(JO_VDP2_SCREEN_NBG2, JO_VDP2_RAM_MAP_NBG2, JO_VDP2_RAM_CELL_NBG2, &nbg2_map, &nbg2_cell,
                                   JO_NBG2_SCREEN, img, palette_id, vertical_flip, enabled);
}

void			                __jo_set_nbg3_8bits_image(jo_img_8bits *img, bool vertical_flip)
{
    jo_vdp2_set_8bits_cells(JO_VDP2_SCREEN_NBG3, JO_VDP2_RAM_MAP_NBG3, JO_VDP2_RAM_CELL_NBG3, &nbg3_map, &nbg3_cell, img, vertical_flip);
}

void			                jo_vdp2_set_nbg3_8bits_image(jo_img_8bits *img, int palette_id, bool vertical_flip, bool enabled)
{
    jo_vdp2_set_8bits_image_screen(JO_VDP2_SCREEN_NBG3, JO_VDP2_RAM_MAP_NBG3, JO_VDP2_RAM_CELL_NBG3, &nbg3_map, &nbg3_cell,
                                   JO_NBG3_SCREEN, img, palette_id, vertical_flip, enabled);
}

/** @brief The blocks of a scroll screen in tiles (see __jo_vdp2_set_tile_screen())
 *  @param screen JO_NBG0_SCREEN (without jo_printf()) to JO_NBG3_SCREEN
 *  @param n Output: JO_VDP2_SCREEN_xxx
 *  @param cells Output: its cells
 *  @param maps Output: its map
 *  @param cell_usage Output: the usage of its cells
 *  @param map_usage Output: the usage of its map
 *  @return false if the screen has no tiles
 */
static bool                     jo_vdp2_tile_screen_blocks(const jo_scroll_screen screen, int * const n, unsigned char *** const cells,
                                                           unsigned short *** const maps, jo_vdp2_ram_usage * const cell_usage,
                                                           jo_vdp2_ram_usage * const map_usage)
{
    switch (screen)
    {
#ifndef JO_COMPILE_WITH_PRINTF_SUPPORT
        case JO_NBG0_SCREEN:
            *n = JO_VDP2_SCREEN_NBG0;
            *cells = &nbg0_cell;
            *maps = &nbg0_map;
            *cell_usage = JO_VDP2_RAM_CELL_NBG0;
            *map_usage = JO_VDP2_RAM_MAP_NBG0;
            return (true);
#endif
        case JO_NBG1_SCREEN:
            *n = JO_VDP2_SCREEN_NBG1;
            *cells = &nbg1_cell;
            *maps = &nbg1_map;
            *cell_usage = JO_VDP2_RAM_CELL_NBG1;
            *map_usage = JO_VDP2_RAM_MAP_NBG1;
            return (true);
        case JO_NBG2_SCREEN:
            *n = JO_VDP2_SCREEN_NBG2;
            *cells = &nbg2_cell;
            *maps = &nbg2_map;
            *cell_usage = JO_VDP2_RAM_CELL_NBG2;
            *map_usage = JO_VDP2_RAM_MAP_NBG2;
            return (true);
        case JO_NBG3_SCREEN:
            *n = JO_VDP2_SCREEN_NBG3;
            *cells = &nbg3_cell;
            *maps = &nbg3_map;
            *cell_usage = JO_VDP2_RAM_CELL_NBG3;
            *map_usage = JO_VDP2_RAM_MAP_NBG3;
            return (true);
        default:
            return (false);
    }
}

void                            __jo_vdp2_free_tile_screen(const jo_scroll_screen screen)
{
    unsigned char               **cells;
    unsigned short              **maps;
    jo_vdp2_ram_usage           cell_usage;
    jo_vdp2_ram_usage           map_usage;
    int                         n;

    if (!jo_vdp2_tile_screen_blocks(screen, &n, &cells, &maps, &cell_usage, &map_usage))
        return;
    JO_REMOVE_FLAG(screen_flags, screen);
    jo_vdp2_set_displayed_screens(screen_flags);
    if (*cells != JO_NULL)
    {
        jo_vdp2_free(*cells);
        *cells = JO_NULL;
    }
    if (*maps != JO_NULL)
    {
        jo_vdp2_free(*maps);
        *maps = JO_NULL;
    }
}

bool                            __jo_vdp2_set_tile_screen(const jo_scroll_screen screen, const unsigned int cell_size,
                                                          const int palette_16_colors, unsigned char ** const cell,
                                                          unsigned short ** const map)
{
    unsigned char               **cells;
    unsigned short              **maps;
    jo_vdp2_ram_usage           cell_usage;
    jo_vdp2_ram_usage           map_usage;
    int                         n;

    if (!jo_vdp2_tile_screen_blocks(screen, &n, &cells, &maps, &cell_usage, &map_usage))
        return (false);
    if (n == JO_VDP2_SCREEN_NBG1)
        __jo_switch_to_8bits_mode();
    if (*cells != JO_NULL)
    {
        jo_vdp2_free(*cells);
        *cells = JO_NULL;
    }
    jo_vdp2_set_plane_size(n, 0);
    __jo_vdp2_screens[n].palette = (unsigned char)(palette_16_colors < 0 ? 0 : palette_16_colors);
    jo_vdp2_set_character_mode(n, palette_16_colors < 0 ? JO_VDP2_COLOR_256 : JO_VDP2_COLOR_16, 0);
    if (*maps == JO_NULL)
        *maps = (unsigned short *)jo_vdp2_malloc(map_usage, JO_VDP2_MAP_SIZE);
    // (the characters of the 4 screens spread over the banks, each bank read 4 times at most in T0 to T3: NBG0 and NBG1 in
    // A, NBG2 in B0, NBG3 in B1 with the text of jo_printf(). NBG2 and NBG3 both in B1 with the text, the characters of
    // NBG3 had no access slot: garbage displayed)
    if (n == JO_VDP2_SCREEN_NBG2)
        *cells = (unsigned char *)__jo_vdp2_malloc_near(cell_usage, cell_size, (const void *)JO_VDP2_VRAM_B0);
    else
        *cells = (unsigned char *)jo_vdp2_malloc(n == JO_VDP2_SCREEN_NBG0 ? JO_VDP2_RAM_CELL_NBG1 : cell_usage, cell_size);
    if (n == JO_VDP2_SCREEN_NBG2 || n == JO_VDP2_SCREEN_NBG3)
        *maps = jo_vdp2_map_near_cells(*maps, map_usage, *cells);
    if (*maps == JO_NULL || *cells == JO_NULL)
        return (false);
    jo_vdp2_set_map(n, *maps);
    jo_vdp2_set_cell(n, *cells, JO_VDP2_PATTERN_1WORD | JO_VDP2_PATTERN_12BIT);
    *cell = *cells;
    *map = *maps;
    JO_ADD_FLAG(screen_flags, screen);
    jo_vdp2_set_displayed_screens(screen_flags);
    return (true);
}

#ifndef JO_COMPILE_WITH_PRINTF_SUPPORT

/*
███╗   ██╗██████╗  ██████╗ ██████╗
████╗  ██║██╔══██╗██╔════╝ ╚════██╗
██╔██╗ ██║██████╔╝██║  ███╗ █████╔╝
██║╚██╗██║██╔══██╗██║   ██║██╔═══╝
██║ ╚████║██████╔╝╚██████╔╝███████╗
╚═╝  ╚═══╝╚═════╝  ╚═════╝ ╚══════╝
*/

/** @brief Fill a map of a font with its first character (a space, see jo_vdp2_set_nbg2_8bits_font()) */
static void                     jo_vdp2_font_clear(unsigned short * const map, const jo_vdp2_font * const font)
{
    register int                i;

    for (JO_ZERO(i); i < MAP_LENGTH; ++i)
        map[i] = font->palette_offset + font->map_offset;
}

/** @brief Write a text in a map of a font: a character missing from the font is its first character */
static void                     jo_vdp2_font_print(unsigned short * const map, const jo_vdp2_font * const font, int x, const int y,
                                                   const char *str)
{
    register int                c;
    register unsigned short     cell;

    x += JO_MULT_BY_64(y);
    // (in the map of 64 x 64 cells, as __jo_vdp2_print(): a text at a line over 63 or near the end of the map was written
    // after the map in the VRAM, over the data after it)
    while (*str != '\0' && x < MAP_LENGTH)
    {
        JO_ZERO(cell);
        for (JO_ZERO(c); font->mapping[c] != '\0'; ++c)
        {
            if (font->mapping[c] == *str)
            {
                cell = c;
                break;
            }
        }
        if (x >= 0)
            map[x] = (JO_MULT_BY_2(cell) | font->palette_offset) + font->map_offset;
        ++str;
        ++x;
    }
}

/** @brief The characters of a font in NBG2 or NBG3 and its palette */
static void                     jo_vdp2_set_font(jo_vdp2_font * const font, char * const mapping, const int palette_id)
{
    font->mapping = mapping;
    font->palette_offset = JO_MULT_BY_4096(palette_id);
}

void                            jo_nbg2_clear(void)
{
#ifdef JO_DEBUG
    if (nbg2_map == JO_NULL)
    {
        jo_core_error("jo_set_nbg2_8bits_font() required");
        return ;
    }
#endif
    jo_vdp2_font_clear(nbg2_map, &nbg2_font);
}

void                            jo_nbg2_print(int x, int y, char * str)
{
#ifdef JO_DEBUG
    if (nbg2_font.mapping == JO_NULL)
    {
        jo_core_error("jo_set_nbg2_8bits_font() required");
        return ;
    }
#endif
    jo_vdp2_font_print(nbg2_map, &nbg2_font, x, y, str);
}

void			                jo_vdp2_set_nbg2_8bits_font(jo_img_8bits *img, char *mapping, int palette_id, bool vertical_flip, bool enabled)
{
#ifdef JO_DEBUG
    // (-1: the palette of jo_create_palette() with the color RAM full)
    if (__JO_INDEX_IS_WRONG(palette_id, JO_PALETTE_MAX, "palette id"))
        return;
    if (img->width != 8)
    {
        jo_core_error("img width must be 8");
        return ;
    }
#endif
    jo_vdp2_set_font(&nbg2_font, mapping, palette_id);
    __jo_set_nbg2_8bits_image(img, vertical_flip);
    nbg2_font.map_offset = JO_VDP2_CELL_TO_MAP_OFFSET(nbg2_cell);
    __jo_pc_text_font(2, nbg2_cell, mapping);
    jo_nbg2_clear();
    if (enabled)
    {
        JO_ADD_FLAG(screen_flags, JO_NBG2_SCREEN);
        jo_vdp2_set_displayed_screens(screen_flags);
    }
}


/*
███╗   ██╗██████╗  ██████╗ ██████╗
████╗  ██║██╔══██╗██╔════╝ ╚════██╗
██╔██╗ ██║██████╔╝██║  ███╗ █████╔╝
██║╚██╗██║██╔══██╗██║   ██║ ╚═══██╗
██║ ╚████║██████╔╝╚██████╔╝██████╔╝
╚═╝  ╚═══╝╚═════╝  ╚═════╝ ╚═════╝
*/

void                            jo_nbg3_clear(void)
{
#ifdef JO_DEBUG
    if (nbg3_map == JO_NULL)
    {
        jo_core_error("jo_set_nbg3_8bits_font() required");
        return ;
    }
#endif
    jo_vdp2_font_clear(nbg3_map, &nbg3_font);
}

void                            jo_nbg3_print(int x, int y, char * str)
{
#ifdef JO_DEBUG
    if (nbg3_font.mapping == JO_NULL)
    {
        jo_core_error("jo_set_nbg3_8bits_font() required");
        return ;
    }
#endif
    jo_vdp2_font_print(nbg3_map, &nbg3_font, x, y, str);
}

void			                jo_vdp2_set_nbg3_8bits_font(jo_img_8bits *img, char *mapping, int palette_id, bool vertical_flip, bool enabled)
{
#ifdef JO_DEBUG
    // (-1: the palette of jo_create_palette() with the color RAM full)
    if (__JO_INDEX_IS_WRONG(palette_id, JO_PALETTE_MAX, "palette id"))
        return;
    if (img->width != 8)
    {
        jo_core_error("img width must be 8");
        return ;
    }
#endif
    jo_vdp2_set_font(&nbg3_font, mapping, palette_id);
    __jo_set_nbg3_8bits_image(img, vertical_flip);
    nbg3_font.map_offset = JO_VDP2_CELL_TO_MAP_OFFSET(nbg3_cell);
    __jo_pc_text_font(3, nbg3_cell, mapping);
    jo_nbg3_clear();
    if (enabled)
    {
        JO_ADD_FLAG(screen_flags, JO_NBG3_SCREEN);
        jo_vdp2_set_displayed_screens(screen_flags);
    }
}


#endif

/*
███████╗ ██████╗██████╗  ██████╗ ██╗     ██╗         ███████╗ ██████╗██████╗ ███████╗███████╗███╗   ██╗███████╗
██╔════╝██╔════╝██╔══██╗██╔═══██╗██║     ██║         ██╔════╝██╔════╝██╔══██╗██╔════╝██╔════╝████╗  ██║██╔════╝
███████╗██║     ██████╔╝██║   ██║██║     ██║         ███████╗██║     ██████╔╝█████╗  █████╗  ██╔██╗ ██║███████╗
╚════██║██║     ██╔══██╗██║   ██║██║     ██║         ╚════██║██║     ██╔══██╗██╔══╝  ██╔══╝  ██║╚██╗██║╚════██║
███████║╚██████╗██║  ██║╚██████╔╝███████╗███████╗    ███████║╚██████╗██║  ██║███████╗███████╗██║ ╚████║███████║
╚══════╝ ╚═════╝╚═╝  ╚═╝ ╚═════╝ ╚══════╝╚══════╝    ╚══════╝ ╚═════╝╚═╝  ╚═╝╚══════╝╚══════╝╚═╝  ╚═══╝╚══════╝
*/


/*
** Glow layers (see glow.c): NBG2 and NBG3, 16 colors characters added to the image below them (the sprites: the 3D view)
*/

/** @brief The registers changed by the glow layers, as they were before (restored by __jo_vdp2_glow_layers_hide()) */
static bool                         __jo_vdp2_glow_layers_shown = false;
static unsigned short               __jo_vdp2_glow_saved_ramctl;
static unsigned short               __jo_vdp2_glow_saved_ccctl;
static unsigned short               __jo_vdp2_glow_saved_prinb;
static unsigned short               __jo_vdp2_glow_saved_craofa;
static bool                         __jo_vdp2_glow_saved_rbg0;

/** @brief CRAOFA: the color RAM offsets of NBG0 and NBG1 (bits 0 to 7), with NBG3 (bits 12 to 14); the shifts of NBG2, NBG3 */
# define JO_VDP2_CRAOFA_NBG01_MASK          (0x00FF)
# define JO_VDP2_CRAOFA_NBG013_MASK         (0x70FF)
# define JO_VDP2_CRAOFA_NBG2_SHIFT          (8)
# define JO_VDP2_CRAOFA_NBG3_SHIFT          (12)

/** @brief Show the glow layers (internal usage, see glow.c)
 *  @param cells Characters (16 colors, in the VRAM bank B0)
 *  @param map2 Map of NBG2 (1 page of 64 x 64 cells, in the bank B0)
 *  @param map3 Map of NBG3, JO_NULL: NBG2 only (NBG3 stays as it is)
 *  @param cram_block Color RAM block of 256 colors of their palettes (0 to 7)
 *  @remarks The rotation screen is hidden (its pattern names are in the bank B0, read by the glow layers instead): the
 *           glows are for the places where the 3D planes are not seen (inside)
 */
void                                __jo_vdp2_glow_layers_show(const void *cells, const void *map2, const void *map3, const int cram_block)
{
    unsigned short                  layers;
    int                             n;

    if (__jo_vdp2_glow_layers_shown)
        return;
    layers = map3 != JO_NULL ? (JO_NBG2_SCREEN | JO_NBG3_SCREEN) : JO_NBG2_SCREEN;
    __jo_vdp2_glow_layers_shown = true;
    __jo_vdp2_glow_saved_ramctl = JO_VDP2_GET(JO_VDP2_RAMCTL);
    __jo_vdp2_glow_saved_ccctl = JO_VDP2_GET(JO_VDP2_CCCTL);
    __jo_vdp2_glow_saved_prinb = JO_VDP2_GET(JO_VDP2_PRINB);
    __jo_vdp2_glow_saved_craofa = JO_VDP2_GET(JO_VDP2_CRAOFA);
    __jo_vdp2_glow_saved_rbg0 = (screen_flags & JO_RBG0_SCREEN) != 0;
    // The bank B0 is not read by the rotation screen (its pattern names): the cycle patterns give its slots to NBG2, NBG3
    JO_REMOVE_FLAG(screen_flags, JO_RBG0_SCREEN);
    JO_VDP2_SET(JO_VDP2_RAMCTL, __jo_vdp2_glow_saved_ramctl & ~JO_VDP2_RAMCTL_ROTATION_DATA(2, 3));
    for (n = JO_VDP2_SCREEN_NBG2; n <= (map3 != JO_NULL ? JO_VDP2_SCREEN_NBG3 : JO_VDP2_SCREEN_NBG2); ++n)
    {
        jo_vdp2_set_character_mode(n, JO_VDP2_COLOR_16, 0);
        jo_vdp2_set_cell(n, cells, JO_VDP2_PATTERN_1WORD | JO_VDP2_PATTERN_12BIT);
        jo_vdp2_set_plane_size(n, 0);
        jo_vdp2_set_map(n, n == JO_VDP2_SCREEN_NBG2 ? map2 : map3);
    }
    // Over the sprites (priority 6), under the text (NBG0, same priority: NBG0 first)
    JO_VDP2_SET(JO_VDP2_PRINB, JO_VDP2_PRIORITY_PAIR(7, 7));
    // Their colors in the block of the color RAM (NBG3 keeps its own when it is not a glow layer: a screen of the game)
    JO_VDP2_SET(JO_VDP2_CRAOFA, (__jo_vdp2_glow_saved_craofa & (map3 != JO_NULL ? JO_VDP2_CRAOFA_NBG01_MASK : JO_VDP2_CRAOFA_NBG013_MASK)) |
                                ((cram_block & 7) << JO_VDP2_CRAOFA_NBG2_SHIFT) |
                                (map3 != JO_NULL ? (cram_block & 7) << JO_VDP2_CRAOFA_NBG3_SHIFT : 0));
    // Color calculation of the layers: added to the image under them
    JO_VDP2_SET(JO_VDP2_CCCTL, (__jo_vdp2_glow_saved_ccctl & ~(JO_VDP2_CCCTL_MODE_MASK | layers)) | JO_VDP2_CCCTL_ADD | layers);
    JO_ADD_FLAG(screen_flags, layers);
    jo_vdp2_set_displayed_screens(screen_flags);
}

/** @brief Hide the glow layers (internal usage, see glow.c): the rotation screen is displayed again */
void                                __jo_vdp2_glow_layers_hide(void)
{
    if (!__jo_vdp2_glow_layers_shown)
        return;
    __jo_vdp2_glow_layers_shown = false;
    JO_REMOVE_FLAG(screen_flags, JO_NBG2_SCREEN | JO_NBG3_SCREEN);
    // (the windows of the glows, see glow.c: through the copy of the registers, else the copy wrote the old bits again)
    JO_VDP2_SET(JO_VDP2_WCTLB, 0);
    JO_VDP2_SET(JO_VDP2_CCCTL, __jo_vdp2_glow_saved_ccctl);
    JO_VDP2_SET(JO_VDP2_PRINB, __jo_vdp2_glow_saved_prinb);
    JO_VDP2_SET(JO_VDP2_CRAOFA, __jo_vdp2_glow_saved_craofa);
    JO_VDP2_SET(JO_VDP2_RAMCTL, __jo_vdp2_glow_saved_ramctl);
    // (the scroll of NBG2, written to the VDP2 directly by the glows: the copy written again)
    JO_VDP2_SET(JO_VDP2_SCXN2, JO_VDP2_GET(JO_VDP2_SCXN2));
    JO_VDP2_SET(JO_VDP2_SCYN2, JO_VDP2_GET(JO_VDP2_SCYN2));
    if (__jo_vdp2_glow_saved_rbg0)
        JO_ADD_FLAG(screen_flags, JO_RBG0_SCREEN);
    jo_vdp2_set_displayed_screens(screen_flags);
}

void        jo_set_displayed_screens(const jo_scroll_screen scroll_screen_flags)
{
    screen_flags = (unsigned int)scroll_screen_flags;
    jo_vdp2_set_displayed_screens(screen_flags);
}

jo_scroll_screen    jo_get_displayed_screens(void)
{
    return ((jo_scroll_screen)screen_flags);
}

void        jo_disable_all_screens_transparency(void)
{
    // Color calculation ratio mode, top image ratio
    JO_VDP2_SET_BITS(JO_VDP2_CCCTL, JO_VDP2_CCCTL_MODE_MASK, 0);
    JO_VDP2_SET_BITS(JO_VDP2_CCCTL, JO_VDP2_ALL_SCREENS_MASK, 0);
    JO_VDP2_SET_BITS(JO_VDP2_BGON, JO_VDP2_SCROLL_SCREENS_MASK << JO_VDP2_BGON_TRANSPARENCY_SHIFT, 0);
}

void        jo_enable_screen_transparency(const jo_scroll_screen screen, const unsigned short transparency_level)
{
    // Color calculation ratio mode, top image ratio
    JO_VDP2_SET_BITS(JO_VDP2_CCCTL, JO_VDP2_CCCTL_MODE_MASK, 0);
    JO_VDP2_SET_BITS(JO_VDP2_CCCTL, JO_VDP2_ALL_SCREENS_MASK, screen & JO_VDP2_ALL_SCREENS_MASK);
    // Color calculation for all sprite priorities (priority number <= 7)
    if (screen & JO_SPRITE_SCREEN)
        JO_VDP2_SET_BITS(JO_VDP2_SPCTL, JO_VDP2_SPCTL_COLOR_CALC_MASK, JO_VDP2_SPCTL_COLOR_CALC_ALL);
    switch (screen)
    {
        case JO_NBG0_SCREEN: JO_VDP2_SET_BITS(JO_VDP2_CCRNA, JO_VDP2_COLOR_RATE_LOW_MASK, transparency_level); break;
        case JO_NBG1_SCREEN: JO_VDP2_SET_BITS(JO_VDP2_CCRNA, JO_VDP2_COLOR_RATE_HIGH_MASK, transparency_level << 8); break;
        case JO_NBG2_SCREEN: JO_VDP2_SET_BITS(JO_VDP2_CCRNB, JO_VDP2_COLOR_RATE_LOW_MASK, transparency_level); break;
        case JO_NBG3_SCREEN: JO_VDP2_SET_BITS(JO_VDP2_CCRNB, JO_VDP2_COLOR_RATE_HIGH_MASK, transparency_level << 8); break;
        case JO_RBG0_SCREEN: JO_VDP2_SET_BITS(JO_VDP2_CCRR, JO_VDP2_COLOR_RATE_LOW_MASK, transparency_level); break;
        case JO_BACK_SCREEN: JO_VDP2_SET_BITS(JO_VDP2_CCRLB, JO_VDP2_COLOR_RATE_HIGH_MASK, transparency_level << 8); break;
        case JO_SPRITE_SCREEN:
            JO_VDP2_SET_BITS(JO_VDP2_CCRSA, JO_VDP2_COLOR_RATE_LOW_MASK | JO_VDP2_COLOR_RATE_HIGH_MASK, (transparency_level << 8) | transparency_level);
            JO_VDP2_SET_BITS(JO_VDP2_CCRSB, JO_VDP2_COLOR_RATE_LOW_MASK | JO_VDP2_COLOR_RATE_HIGH_MASK, (transparency_level << 8) | transparency_level);
            JO_VDP2_SET_BITS(JO_VDP2_CCRSC, JO_VDP2_COLOR_RATE_LOW_MASK | JO_VDP2_COLOR_RATE_HIGH_MASK, (transparency_level << 8) | transparency_level);
            JO_VDP2_SET_BITS(JO_VDP2_CCRSD, JO_VDP2_COLOR_RATE_LOW_MASK | JO_VDP2_COLOR_RATE_HIGH_MASK, (transparency_level << 8) | transparency_level);
            break;
        default: break;
    }
    JO_VDP2_SET_BITS(JO_VDP2_BGON, JO_VDP2_SCROLL_SCREENS_MASK << JO_VDP2_BGON_TRANSPARENCY_SHIFT,
                     (screen & JO_VDP2_SCROLL_SCREENS_MASK) << JO_VDP2_BGON_TRANSPARENCY_SHIFT);
}

/** @brief Priority of the additive sprites (see jo_enable_additive_sprites()): over the rotation screen (4), under the RGB
 *  sprites (6); the priority registers 1 and 2 (5 too) are not used by the engine */
# define JO_VDP2_ADDITIVE_SPRITE_PRIORITY   (5)
/** @brief SPCTL: color calculation of the sprites whose priority is equal to the condition number */
# define JO_VDP2_SPCTL_COLOR_CALC_EQUAL     (1 << 12)

void        jo_enable_additive_sprites(void)
{
    // The register 3 of the sprites (the color bank JO_VDP2_ADDITIVE_SPRITE_BANK)
    JO_VDP2_SET_BITS(JO_VDP2_PRISB, JO_VDP2_PRIORITY_HIGH_MASK, JO_VDP2_PRIORITY_PAIR(JO_VDP2_ADDITIVE_SPRITE_PRIORITY, 0));
    // The color calculation of the sprites of this priority only, mode "add"
    JO_VDP2_SET_BITS(JO_VDP2_SPCTL, JO_VDP2_SPCTL_COLOR_CALC_MASK, JO_VDP2_SPCTL_COLOR_CALC_EQUAL | (JO_VDP2_ADDITIVE_SPRITE_PRIORITY << 8));
    JO_VDP2_SET_BITS(JO_VDP2_CCCTL, JO_VDP2_CCCTL_MODE_MASK | JO_SPRITE_SCREEN, JO_VDP2_CCCTL_ADD | JO_SPRITE_SCREEN);
}

void        jo_disable_additive_sprites(void)
{
    JO_VDP2_SET_BITS(JO_VDP2_CCCTL, JO_VDP2_CCCTL_MODE_MASK | JO_SPRITE_SCREEN, 0);
    JO_VDP2_SET_BITS(JO_VDP2_SPCTL, JO_VDP2_SPCTL_COLOR_CALC_MASK, 0);
}

/*
███╗   ███╗ ██████╗ ██╗   ██╗███████╗     ██╗    ███████╗ ██████╗  ██████╗ ███╗   ███╗
████╗ ████║██╔═══██╗██║   ██║██╔════╝    ██╔╝    ╚══███╔╝██╔═══██╗██╔═══██╗████╗ ████║
██╔████╔██║██║   ██║██║   ██║█████╗     ██╔╝       ███╔╝ ██║   ██║██║   ██║██╔████╔██║
██║╚██╔╝██║██║   ██║╚██╗ ██╔╝██╔══╝    ██╔╝       ███╔╝  ██║   ██║██║   ██║██║╚██╔╝██║
██║ ╚═╝ ██║╚██████╔╝ ╚████╔╝ ███████╗ ██╔╝       ███████╗╚██████╔╝╚██████╔╝██║ ╚═╝ ██║
╚═╝     ╚═╝ ╚═════╝   ╚═══╝  ╚══════╝ ╚═╝        ╚══════╝ ╚═════╝  ╚═════╝ ╚═╝     ╚═╝
*/

void	                        jo_vdp2_move_nbg0(const int x, const int y)
{
    JO_VDP2_SET(JO_VDP2_SCXIN0, x & JO_VDP2_SCROLL_INTEGER_MASK);
    JO_VDP2_SET(JO_VDP2_SCXDN0, 0);
    JO_VDP2_SET(JO_VDP2_SCYIN0, y & JO_VDP2_SCROLL_INTEGER_MASK);
    JO_VDP2_SET(JO_VDP2_SCYDN0, 0);
}

void                            jo_vdp2_move_nbg2(const int x, const int y)
{
    JO_VDP2_SET(JO_VDP2_SCXN2, x & JO_VDP2_SCROLL_INTEGER_MASK);
    JO_VDP2_SET(JO_VDP2_SCYN2, y & JO_VDP2_SCROLL_INTEGER_MASK);
}

void                            jo_vdp2_move_nbg3(const int x, const int y)
{
    JO_VDP2_SET(JO_VDP2_SCXN3, x & JO_VDP2_SCROLL_INTEGER_MASK);
    JO_VDP2_SET(JO_VDP2_SCYN3, y & JO_VDP2_SCROLL_INTEGER_MASK);
}

void	                        jo_vdp2_move_nbg1(const int x, const int y)
{
    JO_VDP2_SET(JO_VDP2_SCXIN1, x & JO_VDP2_SCROLL_INTEGER_MASK);
    JO_VDP2_SET(JO_VDP2_SCXDN1, 0);
    JO_VDP2_SET(JO_VDP2_SCYIN1, y & JO_VDP2_SCROLL_INTEGER_MASK);
    JO_VDP2_SET(JO_VDP2_SCYDN1, 0);
}

void                            jo_vdp2_move_nbg1_fixed(const jo_fixed x, const jo_fixed y)
{
    JO_VDP2_SET(JO_VDP2_SCXIN1, (x >> 16) & JO_VDP2_SCROLL_INTEGER_MASK);
    JO_VDP2_SET(JO_VDP2_SCXDN1, x & JO_VDP2_FRACTION_MASK);
    JO_VDP2_SET(JO_VDP2_SCYIN1, (y >> 16) & JO_VDP2_SCROLL_INTEGER_MASK);
    JO_VDP2_SET(JO_VDP2_SCYDN1, y & JO_VDP2_FRACTION_MASK);
}

void	                        jo_vdp2_zoom_nbg0f(const float width_factor, const float height_factor)
{
    jo_vdp2_set_zoom(JO_VDP2_SCREEN_NBG0, jo_float2fixed(width_factor), jo_float2fixed(height_factor));
}

void	                        jo_vdp2_zoom_nbg1f(const float width_factor, const float height_factor)
{
    jo_vdp2_set_zoom(JO_VDP2_SCREEN_NBG1, jo_float2fixed(width_factor), jo_float2fixed(height_factor));
}

void                            jo_vdp2_zoom_nbg1_fixed(const jo_fixed width_factor, const jo_fixed height_factor)
{
    jo_vdp2_set_zoom(JO_VDP2_SCREEN_NBG1, width_factor, height_factor);
}

void                            jo_vdp2_zoom_nbg0_fixed(const jo_fixed width_factor, const jo_fixed height_factor)
{
    jo_vdp2_set_zoom(JO_VDP2_SCREEN_NBG0, width_factor, height_factor);
}

void                            jo_vdp2_move_nbg0_fixed(const jo_fixed x, const jo_fixed y)
{
    JO_VDP2_SET(JO_VDP2_SCXIN0, (x >> 16) & JO_VDP2_SCROLL_INTEGER_MASK);
    JO_VDP2_SET(JO_VDP2_SCXDN0, x & JO_VDP2_FRACTION_MASK);
    JO_VDP2_SET(JO_VDP2_SCYIN0, (y >> 16) & JO_VDP2_SCROLL_INTEGER_MASK);
    JO_VDP2_SET(JO_VDP2_SCYDN0, y & JO_VDP2_FRACTION_MASK);
}

void                            jo_vdp2_draw_rbg0_plane_a(const bool use_scroll_format_matrix)
{
    jo_vdp2_set_rotation_matrix(0, use_scroll_format_matrix);
}

void                            jo_vdp2_draw_rbg0_plane_b(const bool use_scroll_format_matrix)
{
    // In perspective: the coefficient table and the over mode of the image (see jo_vdp2_draw_rbg0_plane_b_flat())
    JO_VDP2_SET_BITS(JO_VDP2_KTCTL, JO_VDP2_KTCTL_PARAMETER_MASK << 8, JO_VDP2_KTCTL_VALUE << 8);
    JO_VDP2_SET_BITS(JO_VDP2_PLSZ, JO_VDP2_OVER_MODE_MASK << JO_VDP2_PLSZ_RB_OVER_SHIFT, rbg0_over_mode_b << JO_VDP2_PLSZ_RB_OVER_SHIFT);
    jo_vdp2_set_rotation_matrix(1, use_scroll_format_matrix);
}

void                            jo_vdp2_draw_rbg0_plane_b_flat(const int x, const int y)
{
    jo_vdp2_rotation_parameter  *p;

    // No coefficient table: no perspective (and no transparent line)
    JO_VDP2_SET_BITS(JO_VDP2_KTCTL, JO_VDP2_KTCTL_PARAMETER_MASK << 8, 0);
    // Outside of the 4 x 4 planes (above the image): the top left character of the image
    if (rbg0_map_b != JO_NULL)
        JO_VDP2_SET(JO_VDP2_OVPNRB, rbg0_map_b[0]);
    JO_VDP2_SET_BITS(JO_VDP2_PLSZ, JO_VDP2_OVER_MODE_MASK << JO_VDP2_PLSZ_RB_OVER_SHIFT, JO_VDP2_OVER_MODE_CHARACTER << JO_VDP2_PLSZ_RB_OVER_SHIFT);
    // Identity: the pixel (h, v) of the screen shows the point (h + mx, v + my) of the plane. The plane is repeated every
    // 512 pixels horizontally (the image too): mx stays in the second plane of the 4 planes of a row
    p = &__jo_vdp2_rparams[1];
    jo_vdp2_set_default_rotation_parameter(p, __jo_vdp2_ktable_offset[1]);
    p->mx = jo_vdp2_rotation_value(JO_MULT_BY_65536(JO_MOD_POW2(x, JO_VDP2_PLANE_PIXELS) + JO_VDP2_PLANE_PIXELS));
    p->my = jo_vdp2_rotation_value(JO_MULT_BY_65536(y));
    jo_vdp2_rparams_changed();
}

/*
███╗   ███╗ ██████╗ ███████╗ █████╗ ██╗ ██████╗
████╗ ████║██╔═══██╗╚══███╔╝██╔══██╗██║██╔════╝
██╔████╔██║██║   ██║  ███╔╝ ███████║██║██║
██║╚██╔╝██║██║   ██║ ███╔╝  ██╔══██║██║██║
██║ ╚═╝ ██║╚██████╔╝███████╗██║  ██║██║╚██████╗
╚═╝     ╚═╝ ╚═════╝ ╚══════╝╚═╝  ╚═╝╚═╝ ╚═════╝
*/

void                            jo_enable_screen_mozaic(const jo_scroll_screen screens, short x, short y)
{
    if (x < 1)
        x = 1;
    else if (x > 16)
        x = 16;
    if (y < 1)
        y = 1;
    else if (y > 16)
        y = 16;
    JO_VDP2_SET_BITS(JO_VDP2_MZCTL, JO_VDP2_MOSAIC_SIZE_MASK, JO_VDP2_MOSAIC_SIZE(x, y));
    JO_VDP2_SET_BITS(JO_VDP2_MZCTL, JO_VDP2_SCROLL_SCREENS_MASK, screens & JO_VDP2_SCROLL_SCREENS_MASK);
}

void                            jo_disable_all_screen_mozaic(void)
{
    JO_VDP2_SET_BITS(JO_VDP2_MZCTL, JO_VDP2_MOSAIC_SIZE_MASK | JO_VDP2_SCROLL_SCREENS_MASK, 0);
}

/*
 ██████╗ ██████╗ ██╗      ██████╗ ██████╗     ███████╗██╗██╗  ████████╗███████╗██████╗
██╔════╝██╔═══██╗██║     ██╔═══██╗██╔══██╗    ██╔════╝██║██║  ╚══██╔══╝██╔════╝██╔══██╗
██║     ██║   ██║██║     ██║   ██║██████╔╝    █████╗  ██║██║     ██║   █████╗  ██████╔╝
██║     ██║   ██║██║     ██║   ██║██╔══██╗    ██╔══╝  ██║██║     ██║   ██╔══╝  ██╔══██╗
╚██████╗╚██████╔╝███████╗╚██████╔╝██║  ██║    ██║     ██║███████╗██║   ███████╗██║  ██║
 ╚═════╝ ╚═════╝ ╚══════╝ ╚═════╝ ╚═╝  ╚═╝    ╚═╝     ╚═╝╚══════╝╚═╝   ╚══════╝╚═╝  ╚═╝
*/

/** @brief The screens that take the color offset of the sprites (see __jo_vdp2_set_sprite_followers()) */
static unsigned short           jo_vdp2_sprite_followers = 0;

/** @brief The screens of a color offset and the ones that follow the sprites when the sprites are in them */
static unsigned short           jo_vdp2_offset_screens(const jo_scroll_screen screens)
{
    if (screens & JO_SPRITE_SCREEN)
        return ((screens | jo_vdp2_sprite_followers) & JO_VDP2_ALL_SCREENS_MASK);
    return (screens & JO_VDP2_ALL_SCREENS_MASK);
}

void                            __jo_vdp2_set_sprite_followers(const jo_scroll_screen screens)
{
    const unsigned short        sprites = JO_SPRITE_SCREEN & JO_VDP2_ALL_SCREENS_MASK;

    JO_VDP2_SET_BITS(JO_VDP2_CLOFSL, jo_vdp2_sprite_followers, 0);
    jo_vdp2_sprite_followers = screens & JO_VDP2_ALL_SCREENS_MASK & ~sprites;
    JO_VDP2_SET_BITS(JO_VDP2_CLOFEN, jo_vdp2_sprite_followers, (JO_VDP2_GET(JO_VDP2_CLOFEN) & sprites) ? jo_vdp2_sprite_followers : 0);
    JO_VDP2_SET_BITS(JO_VDP2_CLOFSL, jo_vdp2_sprite_followers, (JO_VDP2_GET(JO_VDP2_CLOFSL) & sprites) ? jo_vdp2_sprite_followers : 0);
}

void                            jo_set_screen_color_filter_a(const jo_scroll_screen screens, const short r, const short g, const short b)
{
    const unsigned short        offset_screens = jo_vdp2_offset_screens(screens);

    JO_VDP2_SET(JO_VDP2_COAR, r & JO_VDP2_COLOR_OFFSET_MASK);
    JO_VDP2_SET(JO_VDP2_COAG, g & JO_VDP2_COLOR_OFFSET_MASK);
    JO_VDP2_SET(JO_VDP2_COAB, b & JO_VDP2_COLOR_OFFSET_MASK);
    // Use color offset A and enable color offset
    JO_VDP2_SET_BITS(JO_VDP2_CLOFSL, offset_screens, 0);
    JO_VDP2_SET_BITS(JO_VDP2_CLOFEN, offset_screens, offset_screens);
}

void                            jo_set_screen_color_filter_b(const jo_scroll_screen screens, const short r, const short g, const short b)
{
    const unsigned short        offset_screens = jo_vdp2_offset_screens(screens);

    JO_VDP2_SET(JO_VDP2_COBR, r & JO_VDP2_COLOR_OFFSET_MASK);
    JO_VDP2_SET(JO_VDP2_COBG, g & JO_VDP2_COLOR_OFFSET_MASK);
    JO_VDP2_SET(JO_VDP2_COBB, b & JO_VDP2_COLOR_OFFSET_MASK);
    // Use color offset B and enable color offset
    JO_VDP2_SET_BITS(JO_VDP2_CLOFSL, offset_screens, offset_screens);
    JO_VDP2_SET_BITS(JO_VDP2_CLOFEN, offset_screens, offset_screens);
}

void                            jo_disable_screen_color_filter(const jo_scroll_screen screens)
{
    JO_VDP2_SET_BITS(JO_VDP2_CLOFEN, jo_vdp2_offset_screens(screens), 0);
}

void                            jo_fade_screens(const jo_scroll_screen screens, const short from, const short to, const int frames)
{
    unsigned int                vblank;
    int                         k;
    short                       level;

    for (k = 0; k <= frames; ++k)
    {
        // (0 frames: to at once)
        level = frames <= 0 ? to : (short)(from + (to - from) * k / frames);
        // (in a frame of jo_core_run() too: the frame doesn't end during the wait)
        __jo_vdp2_at_next_vblank = true;
        jo_set_screen_color_filter_a(screens, level, level, level);
        __jo_vdp2_at_next_vblank = false;
        vblank = jo_core_get_vblank_count();
        while (jo_core_get_vblank_count() == vblank)
            JO_HARDWARE_WAIT();
    }
}


/*
** Windows, color calculation and shadows
*/

/** @brief WCTLA to WCTLC: the bits of a window for a screen (area: 1 = the outside of the window, enable) */
# define JO_VDP2_WINDOW_OUTSIDE_BIT(W)      ((W) == JO_VDP2_WINDOW_1 ? 4 : 1)
# define JO_VDP2_WINDOW_ENABLE_BIT(W)       ((W) == JO_VDP2_WINDOW_1 ? 8 : 2)
# define JO_VDP2_WINDOW_BITS(W)             ((W) == JO_VDP2_WINDOW_1 ? 12 : 3)
/** @brief LWTAnU: line window enable */
# define JO_VDP2_LINE_WINDOW_ENABLE         (1 << 15)
/** @brief Window coordinates (10 bits) */
# define JO_VDP2_WINDOW_COORDINATE_MASK     (0x3FF)
/** @brief SDCTL: the screens that receive the shadows */
# define JO_VDP2_SDCTL_SCREENS_MASK         (0x003F)
/** @brief CCCTL: the screens with a color calculation */
# define JO_VDP2_CCCTL_SCREENS_MASK         (0x007F)
/** @brief CCCTL: extended color calculation (EXCCEN) */
# define JO_VDP2_CCCTL_EXTENDED             (1 << 10)
/** @brief CCCTL: gradation calculation (BOKEN) */
# define JO_VDP2_CCCTL_BLUR                 (1 << 15)
/** @brief CCCTL: screen of the gradation calculation (BOKN) */
# define JO_VDP2_CCCTL_BLUR_SHIFT           (12)
# define JO_VDP2_CCCTL_BLUR_MASK            (0xF000)
/** @brief RAMCTL: color RAM mode bits */
# define JO_VDP2_RAMCTL_CRAM_MODE_SHIFT     (12)
# define JO_VDP2_RAMCTL_CRAM_MODE_MASK      (3 << JO_VDP2_RAMCTL_CRAM_MODE_SHIFT)
/** @brief Colors of the color RAM in the modes of 1024 colors */
# define JO_VDP2_CRAM_1024_COLORS           (1024)
/** @brief A color of 24 bits: its bit of color calculation */
# define JO_VDP2_COLOR_24_MSB               (0x80000000)
/** @brief A color of 15 bits: green and blue */
# define JO_VDP2_COLOR_15_GREEN_SHIFT       (5)
# define JO_VDP2_COLOR_15_BLUE_SHIFT        (10)
/** @brief A component of 5 bits in 8 bits (31: 255), and back */
# define JO_VDP2_5_TO_8_BITS(C)             (((C) << 3) | ((C) >> 2))
# define JO_VDP2_8_TO_5_BITS(C)             ((C) >> 3)
/** @brief The color RAM mode chosen by the game (the blur takes the mode 0 while it is enabled) */
static jo_vdp2_color_ram_mode           __jo_vdp2_color_ram_mode = JO_VDP2_COLOR_RAM_2048;
/** @brief SFPRMD and SFCCMD: special function by dot (special function codes) */
# define JO_VDP2_SPECIAL_BY_DOT             (2)
/** @brief Screens with special functions: NBG0 to NBG3 and RBG0 */
# define JO_VDP2_SPECIAL_SCREENS_MASK       (0x001F)
/** @brief BMPNA and BMPNB: special priority and special color calculation bits of a bitmap */
# define JO_VDP2_BMPN_SPECIAL_PRIORITY_SHIFT (5)
# define JO_VDP2_BMPN_SPECIAL_BLEND_SHIFT   (4)
# define JO_VDP2_BMPN_SPECIAL_MASK          (0x0030)
/** @brief Lines of a line window table (the most lines of a screen) */
# define JO_VDP2_LINE_WINDOW_LINES          (512)

/** @brief The line window tables of each window (JO_VDP2_LINE_WINDOW_TABLES, or 1 when the VDP2 memory was short), the
 *  one of the last frame and its number (__jo_vdp1_frame_tag()) */
static unsigned short                   *__jo_vdp2_line_window[2] = {JO_NULL, JO_NULL};
static int                              __jo_vdp2_line_window_count[2] = {0, 0};
static int                              __jo_vdp2_line_window_current[2] = {0, 0};
static unsigned int                     __jo_vdp2_line_window_tag[2] = {0, 0};

/** @brief The line window table of the frame: a table per frame (the window goes with its image, the tables of the frames
 *  waiting are kept), the same one for every call of a frame
 *  @param window JO_VDP2_WINDOW_0 or JO_VDP2_WINDOW_1
 *  @return The table (JO_VDP2_LINE_WINDOW_LINES x 2 coordinates), JO_NULL when the VDP2 memory is full
 */
static unsigned short                   *jo_vdp2_line_window_table(const int window)
{
    unsigned int                        tag;

    if (__jo_vdp2_line_window[window] == JO_NULL)
    {
        __jo_vdp2_line_window_count[window] = JO_VDP2_LINE_WINDOW_TABLES;
        __jo_vdp2_line_window[window] = (unsigned short *)__jo_vdp2_malloc_try(JO_VDP2_LINE_COLOR_TABLE,
                                                                              JO_VDP2_LINE_WINDOW_TABLES * JO_VDP2_LINE_WINDOW_LINES * 4);
        // (the VDP2 memory short: one table, written while it may be displayed)
        if (__jo_vdp2_line_window[window] == JO_NULL)
        {
            __jo_vdp2_line_window_count[window] = 1;
            __jo_vdp2_line_window[window] = (unsigned short *)jo_vdp2_malloc(JO_VDP2_LINE_COLOR_TABLE, JO_VDP2_LINE_WINDOW_LINES * 4);
        }
        if (__jo_vdp2_line_window[window] == JO_NULL)
            return (JO_NULL);
        JO_ZERO(__jo_vdp2_line_window_current[window]);
        __jo_vdp2_line_window_tag[window] = __jo_vdp1_frame_tag();
    }
    tag = __jo_vdp1_frame_tag();
    if (tag != __jo_vdp2_line_window_tag[window])
    {
        __jo_vdp2_line_window_tag[window] = tag;
        if (++__jo_vdp2_line_window_current[window] >= __jo_vdp2_line_window_count[window])
            JO_ZERO(__jo_vdp2_line_window_current[window]);
    }
    return (__jo_vdp2_line_window[window] + __jo_vdp2_line_window_current[window] * JO_VDP2_LINE_WINDOW_LINES * 2);
}

/** @brief A line of a window table without pixel: its left and its right after the screen */
# define JO_VDP2_NO_WINDOW_LINE         (JO_VDP2_WINDOW_COORDINATE_MASK << 16 | JO_VDP2_WINDOW_COORDINATE_MASK)

/** @brief A horizontal coordinate of a window: in the normal resolutions (320 and 352 pixels), the bit 0 is not used */
static  __jo_force_inline unsigned short jo_vdp2_window_x(const int x)
{
    return ((unsigned short)((__jo_screen.hires ? x : x << 1) & JO_VDP2_WINDOW_COORDINATE_MASK));
}

/** @brief The window control register of a screen and the unit of its bits (1: low byte, 256: high byte)
 *  @return false if the screen has no window
 */
static bool                             jo_vdp2_window_control(const jo_scroll_screen screen, volatile unsigned short **reg, unsigned int *unit)
{
    switch (screen)
    {
        case JO_NBG0_SCREEN: *reg = &JO_VDP2_WCTLA; *unit = 1; return (true);
        case JO_NBG1_SCREEN: *reg = &JO_VDP2_WCTLA; *unit = 256; return (true);
        case JO_NBG2_SCREEN: *reg = &JO_VDP2_WCTLB; *unit = 1; return (true);
        case JO_NBG3_SCREEN: *reg = &JO_VDP2_WCTLB; *unit = 256; return (true);
        case JO_RBG0_SCREEN: *reg = &JO_VDP2_WCTLC; *unit = 1; return (true);
        case JO_SPRITE_SCREEN: *reg = &JO_VDP2_WCTLC; *unit = 256; return (true);
        default: return (false);
    }
}

static void                             jo_vdp2_set_window_registers(const int window, const int left, const int top, const int right, const int bottom)
{
    if (window == JO_VDP2_WINDOW_0)
    {
        JO_VDP2_SET(JO_VDP2_WPSX0, jo_vdp2_window_x(left));
        JO_VDP2_SET(JO_VDP2_WPSY0, (unsigned short)(top & JO_VDP2_WINDOW_COORDINATE_MASK));
        JO_VDP2_SET(JO_VDP2_WPEX0, jo_vdp2_window_x(right));
        JO_VDP2_SET(JO_VDP2_WPEY0, (unsigned short)(bottom & JO_VDP2_WINDOW_COORDINATE_MASK));
    }
    else
    {
        JO_VDP2_SET(JO_VDP2_WPSX1, jo_vdp2_window_x(left));
        JO_VDP2_SET(JO_VDP2_WPSY1, (unsigned short)(top & JO_VDP2_WINDOW_COORDINATE_MASK));
        JO_VDP2_SET(JO_VDP2_WPEX1, jo_vdp2_window_x(right));
        JO_VDP2_SET(JO_VDP2_WPEY1, (unsigned short)(bottom & JO_VDP2_WINDOW_COORDINATE_MASK));
    }
}

void                                    jo_vdp2_set_window(const int window, int x, int y, int width, int height)
{
    if (window != JO_VDP2_WINDOW_0 && window != JO_VDP2_WINDOW_1)
        return;
    if (x < 0)
    {
        width += x;
        JO_ZERO(x);
    }
    if (y < 0)
    {
        height += y;
        JO_ZERO(y);
    }
    if (window == JO_VDP2_WINDOW_0)
        JO_VDP2_SET(JO_VDP2_LWTA0U, 0);
    else
        JO_VDP2_SET(JO_VDP2_LWTA1U, 0);
    if (x + width > __jo_screen.width)
        width = __jo_screen.width - x;
    if (y + height > __jo_screen.height)
        height = __jo_screen.height - y;
    if (width <= 0 || height <= 0)
        jo_vdp2_set_window_registers(window, 1, 1, 0, 0);
    else
        jo_vdp2_set_window_registers(window, x, y, x + width - 1, y + height - 1);
}

bool                                    jo_vdp2_set_window_lines(const int window, const int top, const int count, const short * const left, const short * const right)
{
    volatile unsigned int               *line;
    unsigned short                      *table;
    unsigned int                        offset;
    int                                 unit;
    int                                 last;
    int                                 first_line;
    int                                 end_line;
    int                                 start;
    int                                 stop;
    int                                 i;

    if (window != JO_VDP2_WINDOW_0 && window != JO_VDP2_WINDOW_1)
        return (false);
    if ((table = jo_vdp2_line_window_table(window)) == JO_NULL)
        return (false);
    line = (volatile unsigned int *)table;
    last = __jo_screen.width - 1;
    // (see jo_vdp2_window_x(): the left and the right in 1 write)
    unit = __jo_screen.hires ? 1 : 2;
    first_line = JO_CLAMP(top, 0, JO_VDP2_LINE_WINDOW_LINES);
    end_line = JO_CLAMP(top + count, first_line, JO_VDP2_LINE_WINDOW_LINES);
    for (JO_ZERO(i); i < first_line; ++i)
        *line++ = JO_VDP2_NO_WINDOW_LINE;
    for (; i < end_line; ++i)
    {
        start = left[i - top];
        stop = right[i - top];
        // (in the screen: a right end after the screen was wrapped by the 10 bits of the coordinate, a line out of the
        // screen at the left was shown as a column of 1 pixel)
        if (start > stop || stop < 0 || start > last)
        {
            *line++ = JO_VDP2_NO_WINDOW_LINE;
            continue;
        }
        if (start < 0)
            JO_ZERO(start);
        if (stop > last)
            stop = last;
        *line++ = (unsigned int)((start << 16 | stop) * unit);
    }
    for (; i < JO_VDP2_LINE_WINDOW_LINES; ++i)
        *line++ = JO_VDP2_NO_WINDOW_LINE;
    jo_vdp2_set_window_registers(window, 0, 0, __jo_screen.width - 1, __jo_screen.height - 1);
    offset = jo_vdp2_vram_offset(table) >> 1;
    if (window == JO_VDP2_WINDOW_0)
    {
        JO_VDP2_SET(JO_VDP2_LWTA0U, JO_VDP2_LINE_WINDOW_ENABLE | ((offset >> 16) & JO_VDP2_TABLE_ADDRESS_HIGH_MASK));
        JO_VDP2_SET(JO_VDP2_LWTA0L, offset & JO_VDP2_TABLE_ADDRESS_LOW_MASK);
    }
    else
    {
        JO_VDP2_SET(JO_VDP2_LWTA1U, JO_VDP2_LINE_WINDOW_ENABLE | ((offset >> 16) & JO_VDP2_TABLE_ADDRESS_HIGH_MASK));
        JO_VDP2_SET(JO_VDP2_LWTA1L, offset & JO_VDP2_TABLE_ADDRESS_LOW_MASK);
    }
    return (true);
}

bool                                    jo_vdp2_set_window_circle(const int window, const int x, const int y, const int radius)
{
    short                               left[JO_VDP2_LINE_WINDOW_LINES];
    short                               right[JO_VDP2_LINE_WINDOW_LINES];
    int                                 count;
    int                                 dy;
    int                                 dx;
    int                                 i;

    count = JO_MIN(2 * radius + 1, JO_VDP2_LINE_WINDOW_LINES);
    for (JO_ZERO(i); i < count; ++i)
    {
        dy = i - radius;
        dx = (int)jo_sqrt((unsigned int)(radius * radius - dy * dy));
        left[i] = (short)(x - dx);
        right[i] = (short)(x + dx);
    }
    return (jo_vdp2_set_window_lines(window, y - radius, count, left, right));
}

void                                    jo_vdp2_enable_window(const jo_scroll_screen screens, const int window, const jo_vdp2_window_area area)
{
    volatile unsigned short             *reg;
    unsigned int                        unit;
    unsigned int                        screen;

    if (window != JO_VDP2_WINDOW_0 && window != JO_VDP2_WINDOW_1)
        return;
    for (screen = JO_NBG0_SCREEN; screen <= JO_SPRITE_SCREEN; screen <<= 1)
        if ((screens & screen) && jo_vdp2_window_control((jo_scroll_screen)screen, &reg, &unit))
            jo_vdp2_shadow_set_bits(JO_VDP2_REG_INDEX(*reg), JO_VDP2_WINDOW_BITS(window) * unit,
                                    (JO_VDP2_WINDOW_ENABLE_BIT(window) | (area == JO_VDP2_WINDOW_SHOW_INSIDE ? JO_VDP2_WINDOW_OUTSIDE_BIT(window) : 0)) * unit);
}

void                                    jo_vdp2_disable_window(const jo_scroll_screen screens)
{
    volatile unsigned short             *reg;
    unsigned int                        unit;
    unsigned int                        screen;

    for (screen = JO_NBG0_SCREEN; screen <= JO_SPRITE_SCREEN; screen <<= 1)
        if ((screens & screen) && jo_vdp2_window_control((jo_scroll_screen)screen, &reg, &unit))
            jo_vdp2_shadow_set_bits(JO_VDP2_REG_INDEX(*reg), (JO_VDP2_WINDOW_BITS(JO_VDP2_WINDOW_0) | JO_VDP2_WINDOW_BITS(JO_VDP2_WINDOW_1)) * unit, 0);
}

void                                    jo_vdp2_set_blend_mode(const jo_vdp2_blend_mode mode)
{
    JO_VDP2_SET_BITS(JO_VDP2_CCCTL, JO_VDP2_CCCTL_MODE_MASK, ((mode & JO_VDP2_BLEND_ADD) ? JO_VDP2_CCCTL_ADD : 0) |
                                                         ((mode & JO_VDP2_BLEND_EXTENDED) ? JO_VDP2_CCCTL_EXTENDED : 0));
}

bool                                    jo_vdp2_enable_blur(const jo_scroll_screen screen)
{
    unsigned short                      source;

    // (no blur in the 640 and 704 pixels modes: the color RAM keeps its mode; nor with the colors of 24 bits: the mode 0
    // reads them as colors of 15 bits)
    if (__jo_screen.hires || __jo_vdp2_color_ram_mode == JO_VDP2_COLOR_RAM_1024_24_BITS)
        return (false);
    switch (screen)
    {
        case JO_SPRITE_SCREEN: source = 0; break;
        case JO_RBG0_SCREEN: source = 1; break;
        case JO_NBG0_SCREEN: source = 2; break;
        case JO_NBG1_SCREEN: source = 4; break;
        case JO_NBG2_SCREEN: source = 5; break;
        case JO_NBG3_SCREEN: source = 6; break;
        default: return (false);
    }
    JO_VDP2_SET_BITS(JO_VDP2_RAMCTL, JO_VDP2_RAMCTL_CRAM_MODE_MASK, 0);
    JO_VDP2_SET_BITS(JO_VDP2_CCCTL, JO_VDP2_CCCTL_BLUR_MASK, JO_VDP2_CCCTL_BLUR | (source << JO_VDP2_CCCTL_BLUR_SHIFT));
    return (true);
}

void                                    jo_vdp2_disable_blur(void)
{
    JO_VDP2_SET_BITS(JO_VDP2_CCCTL, JO_VDP2_CCCTL_BLUR_MASK, 0);
    JO_VDP2_SET_BITS(JO_VDP2_RAMCTL, JO_VDP2_RAMCTL_CRAM_MODE_MASK, (unsigned int)__jo_vdp2_color_ram_mode << JO_VDP2_RAMCTL_CRAM_MODE_SHIFT);
}

/** @brief The colors of 15 bits of the color RAM written again as colors of 24 bits (the color n of 15 bits is the word n,
 *  the color n of 24 bits the words 2n and 2n + 1: from the last color, each one read before it is written over)
 */
static void                             jo_vdp2_color_ram_to_24_bits(void)
{
    volatile unsigned short             *colors;
    volatile unsigned int               *colors_24;
    unsigned int                        c;
    register int                        i;

    colors = (volatile unsigned short *)JO_VDP2_CRAM;
    colors_24 = (volatile unsigned int *)JO_VDP2_CRAM;
    for (i = JO_VDP2_CRAM_1024_COLORS - 1; i >= 0; --i)
    {
        c = colors[i];
        colors_24[i] = ((c & JO_COLOR_SATURN_MSB) ? JO_VDP2_COLOR_24_MSB : 0) |
                       JO_COLOR_24_BITS(JO_VDP2_5_TO_8_BITS(JO_COLOR_SATURN_GET_R(c)), JO_VDP2_5_TO_8_BITS(JO_COLOR_SATURN_GET_G(c)),
                                        JO_VDP2_5_TO_8_BITS(JO_COLOR_SATURN_GET_B(c)));
    }
}

/** @brief The colors of 24 bits of the color RAM written again as colors of 15 bits (from the first color) */
static void                             jo_vdp2_color_ram_to_15_bits(void)
{
    volatile unsigned short             *colors;
    volatile unsigned int               *colors_24;
    unsigned int                        c;
    register int                        i;

    colors = (volatile unsigned short *)JO_VDP2_CRAM;
    colors_24 = (volatile unsigned int *)JO_VDP2_CRAM;
    for (JO_ZERO(i); i < JO_VDP2_CRAM_1024_COLORS; ++i)
    {
        c = colors_24[i];
        colors[i] = (unsigned short)(((c & JO_VDP2_COLOR_24_MSB) ? JO_COLOR_SATURN_MSB : 0) |
                                     (JO_VDP2_8_TO_5_BITS((c >> JO_COLOR_24_BITS_BLUE_SHIFT) & JO_COLOR_24_BITS_MASK) << JO_VDP2_COLOR_15_BLUE_SHIFT) |
                                     (JO_VDP2_8_TO_5_BITS((c >> JO_COLOR_24_BITS_GREEN_SHIFT) & JO_COLOR_24_BITS_MASK) << JO_VDP2_COLOR_15_GREEN_SHIFT) |
                                     JO_VDP2_8_TO_5_BITS(c & JO_COLOR_24_BITS_MASK));
    }
}

bool                                    jo_vdp2_set_color_ram_mode(const jo_vdp2_color_ram_mode mode)
{
    if (mode == __jo_vdp2_color_ram_mode)
        return (true);
    // (the palettes after the first half, not displayed with 1024 colors; the blur, that holds the mode 0)
    if ((mode != JO_VDP2_COLOR_RAM_2048 && __jo_current_palette_id >= JO_PALETTE_MAX / 2) ||
        (JO_VDP2_GET(JO_VDP2_CCCTL) & JO_VDP2_CCCTL_BLUR))
        return (false);
    if (mode == JO_VDP2_COLOR_RAM_1024_24_BITS)
        jo_vdp2_color_ram_to_24_bits();
    else if (__jo_vdp2_color_ram_mode == JO_VDP2_COLOR_RAM_1024_24_BITS)
        jo_vdp2_color_ram_to_15_bits();
    __jo_vdp2_color_ram_mode = mode;
    __jo_vdp2_palette_count = mode == JO_VDP2_COLOR_RAM_2048 ? JO_PALETTE_MAX : JO_PALETTE_MAX / 2;
    JO_VDP2_SET_BITS(JO_VDP2_RAMCTL, JO_VDP2_RAMCTL_CRAM_MODE_MASK, (unsigned int)mode << JO_VDP2_RAMCTL_CRAM_MODE_SHIFT);
    return (true);
}

jo_vdp2_color_ram_mode                  jo_vdp2_get_color_ram_mode(void)
{
    return (__jo_vdp2_color_ram_mode);
}

void                                    jo_vdp2_set_special_colors(const unsigned char codes)
{
    JO_VDP2_SET(JO_VDP2_SFSEL, 0);
    JO_VDP2_SET(JO_VDP2_SFCODE, codes);
}

/** @brief The special bits of the characters and of the bitmaps, and the special function modes (by dot) of the screens */
static void                             jo_vdp2_update_special_functions(void)
{
    unsigned short                      priority;
    unsigned short                      blend;
    unsigned short                      bitmap;
    int                                 n;

    JO_ZERO(priority);
    JO_ZERO(blend);
    for (JO_ZERO(n); n < JO_VDP2_SCREEN_COUNT; ++n)
    {
        if (__jo_vdp2_special_priority_screens & __jo_bits[n])
            priority |= JO_VDP2_SPECIAL_BY_DOT * __jo_bits[JO_MULT_BY_2(n)];
        if (__jo_vdp2_special_blend_screens & __jo_bits[n])
            blend |= JO_VDP2_SPECIAL_BY_DOT * __jo_bits[JO_MULT_BY_2(n)];
        jo_vdp2_update_pattern_register(n);
    }
    JO_VDP2_SET(JO_VDP2_SFPRMD, priority);
    JO_VDP2_SET(JO_VDP2_SFCCMD, blend);
    JO_ZERO(bitmap);
    for (JO_ZERO(n); n < 2; ++n)
        bitmap |= (((__jo_vdp2_special_priority_screens >> n) & 1) << JO_VDP2_BMPN_SPECIAL_PRIORITY_SHIFT |
                   ((__jo_vdp2_special_blend_screens >> n) & 1) << JO_VDP2_BMPN_SPECIAL_BLEND_SHIFT) << JO_MULT_BY_8(n);
    JO_VDP2_SET_BITS(JO_VDP2_BMPNA, JO_VDP2_BMPN_SPECIAL_MASK | (JO_VDP2_BMPN_SPECIAL_MASK << 8), bitmap);
    JO_VDP2_SET_BITS(JO_VDP2_BMPNB, JO_VDP2_BMPN_SPECIAL_MASK,
                     ((__jo_vdp2_special_priority_screens >> JO_VDP2_SCREEN_RBG0) & 1) << JO_VDP2_BMPN_SPECIAL_PRIORITY_SHIFT |
                     ((__jo_vdp2_special_blend_screens >> JO_VDP2_SCREEN_RBG0) & 1) << JO_VDP2_BMPN_SPECIAL_BLEND_SHIFT);
}

void                                    jo_vdp2_enable_special_priority(const jo_scroll_screen screens)
{
    __jo_vdp2_special_priority_screens |= (unsigned short)(screens & JO_VDP2_SPECIAL_SCREENS_MASK);
    jo_vdp2_update_special_functions();
}

void                                    jo_vdp2_disable_special_priority(const jo_scroll_screen screens)
{
    __jo_vdp2_special_priority_screens &= (unsigned short)~screens;
    jo_vdp2_update_special_functions();
}

void                                    jo_vdp2_enable_special_blend(const jo_scroll_screen screens)
{
    __jo_vdp2_special_blend_screens |= (unsigned short)(screens & JO_VDP2_SPECIAL_SCREENS_MASK);
    jo_vdp2_update_special_functions();
}

void                                    jo_vdp2_disable_special_blend(const jo_scroll_screen screens)
{
    __jo_vdp2_special_blend_screens &= (unsigned short)~screens;
    jo_vdp2_update_special_functions();
}

/** @brief Condition of the color calculation of the sprites (jo_vdp2_blend_rgb_sprites_only()) */
static unsigned short                   __jo_vdp2_sprite_blend_condition = JO_VDP2_SPCTL_COLOR_CALC_ALL;

void                                    jo_vdp2_blend_rgb_sprites_only(const bool rgb_only)
{
    __jo_vdp2_sprite_blend_condition = rgb_only ? JO_VDP2_SPCTL_COLOR_CALC_MSB : JO_VDP2_SPCTL_COLOR_CALC_ALL;
    if (JO_VDP2_GET(JO_VDP2_CCCTL) & JO_SPRITE_SCREEN)
        JO_VDP2_SET_BITS(JO_VDP2_SPCTL, JO_VDP2_SPCTL_COLOR_CALC_MASK, __jo_vdp2_sprite_blend_condition);
}

void                                    jo_vdp2_blend_sprites_of_priority(const unsigned char priority)
{
    __jo_vdp2_sprite_blend_condition = priority == 0 ? JO_VDP2_SPCTL_COLOR_CALC_ALL :
                                       (unsigned short)(JO_VDP2_SPCTL_COLOR_CALC_EQUAL | ((priority & JO_VDP2_PRIORITY_LOW_MASK) << 8));
    if (JO_VDP2_GET(JO_VDP2_CCCTL) & JO_SPRITE_SCREEN)
        JO_VDP2_SET_BITS(JO_VDP2_SPCTL, JO_VDP2_SPCTL_COLOR_CALC_MASK, __jo_vdp2_sprite_blend_condition);
}

void                                    jo_vdp2_enable_blend(const jo_scroll_screen screens, unsigned char ratio)
{
    unsigned short                      both;

    if (ratio > JO_VDP2_BLEND_RATIO_MAX)
        ratio = JO_VDP2_BLEND_RATIO_MAX;
    both = (unsigned short)((ratio << 8) | ratio);
    if (screens & JO_NBG0_SCREEN)
        JO_VDP2_SET_BITS(JO_VDP2_CCRNA, JO_VDP2_COLOR_RATE_LOW_MASK, ratio);
    if (screens & JO_NBG1_SCREEN)
        JO_VDP2_SET_BITS(JO_VDP2_CCRNA, JO_VDP2_COLOR_RATE_HIGH_MASK, ratio << 8);
    if (screens & JO_NBG2_SCREEN)
        JO_VDP2_SET_BITS(JO_VDP2_CCRNB, JO_VDP2_COLOR_RATE_LOW_MASK, ratio);
    if (screens & JO_NBG3_SCREEN)
        JO_VDP2_SET_BITS(JO_VDP2_CCRNB, JO_VDP2_COLOR_RATE_HIGH_MASK, ratio << 8);
    if (screens & JO_RBG0_SCREEN)
        JO_VDP2_SET_BITS(JO_VDP2_CCRR, JO_VDP2_COLOR_RATE_LOW_MASK, ratio);
    // (JO_BACK_SCREEN is also JO_LNCL_SCREEN: the ratio of the back screen and of the line color screen)
    if (screens & JO_BACK_SCREEN)
        JO_VDP2_SET(JO_VDP2_CCRLB, both);
    if (screens & JO_SPRITE_SCREEN)
    {
        JO_VDP2_SET_BITS(JO_VDP2_SPCTL, JO_VDP2_SPCTL_COLOR_CALC_MASK, __jo_vdp2_sprite_blend_condition);
        JO_VDP2_SET(JO_VDP2_CCRSA, both);
        JO_VDP2_SET(JO_VDP2_CCRSB, both);
        JO_VDP2_SET(JO_VDP2_CCRSC, both);
        JO_VDP2_SET(JO_VDP2_CCRSD, both);
    }
    JO_VDP2_SET_BITS(JO_VDP2_CCCTL, screens & JO_VDP2_CCCTL_SCREENS_MASK, screens & JO_VDP2_CCCTL_SCREENS_MASK);
}

void                                    jo_vdp2_disable_blend(const jo_scroll_screen screens)
{
    JO_VDP2_SET_BITS(JO_VDP2_CCCTL, screens & JO_VDP2_CCCTL_SCREENS_MASK, 0);
    if (screens & JO_SPRITE_SCREEN)
        JO_VDP2_SET_BITS(JO_VDP2_SPCTL, JO_VDP2_SPCTL_COLOR_CALC_MASK, 0);
}

/*
** Line color screen
*/

/** @brief LCTAU: one color per line (0: one color for the whole screen) */
# define JO_VDP2_LCTAU_LINE_MODE            (1 << 15)
/** @brief LNCLEN: the line color screen inserted under NBG0 to NBG3 and RBG0 (bits 0 to 4) and the sprites (bit 5) */
# define JO_VDP2_LNCLEN_SCREENS_MASK        (0x001F)
# define JO_VDP2_LNCLEN_SPRITE              (1 << 5)
/** @brief A line color: an index of the color RAM (11 bits) */
# define JO_VDP2_LINE_COLOR_MASK            (0x07FF)

/** @brief Line color tables (2: the table displayed is not changed during the display), and the single color */
static unsigned short                   *__jo_vdp2_line_colors[2] = {JO_NULL, JO_NULL};
static int                              __jo_vdp2_line_colors_index = 0;
static unsigned short                   *__jo_vdp2_line_color = JO_NULL;

static void                             jo_vdp2_set_line_color_table(const unsigned short * const table, const bool per_line)
{
    unsigned int                        offset;

    offset = jo_vdp2_vram_offset(table) >> 1;
    JO_VDP2_SET(JO_VDP2_LCTAU, (per_line ? JO_VDP2_LCTAU_LINE_MODE : 0) | ((offset >> 16) & JO_VDP2_TABLE_ADDRESS_HIGH_MASK));
    JO_VDP2_SET(JO_VDP2_LCTAL, offset & JO_VDP2_TABLE_ADDRESS_LOW_16BITS_MASK);
}

bool                                    jo_vdp2_set_line_colors(const unsigned short * const colors, const int count)
{
    unsigned short                      *table;
    int                                 line;

#ifdef JO_DEBUG
    if (colors == JO_NULL || count <= 0)
    {
        jo_core_error("colors is null or count <= 0");
        return (false);
    }
#endif
    __jo_vdp2_line_colors_index ^= 1;
    if ((table = __jo_vdp2_line_colors[__jo_vdp2_line_colors_index]) == JO_NULL &&
        (table = __jo_vdp2_line_colors[__jo_vdp2_line_colors_index] =
         (unsigned short *)jo_vdp2_malloc(JO_VDP2_LINE_COLOR_TABLE, JO_VDP2_LINE_COLOR_LINES * sizeof(unsigned short))) == JO_NULL)
    {
#ifdef JO_DEBUG
        jo_core_error("Out of VDP2 memory");
#endif
        return (false);
    }
    // (the lines after count: the last color)
    for (JO_ZERO(line); line < JO_VDP2_LINE_COLOR_LINES; ++line)
        table[line] = colors[line < count ? line : count - 1] & JO_VDP2_LINE_COLOR_MASK;
    jo_vdp2_set_line_color_table(table, true);
    return (true);
}

bool                                    jo_vdp2_set_line_color(const unsigned short color)
{
    if (__jo_vdp2_line_color == JO_NULL &&
        (__jo_vdp2_line_color = (unsigned short *)jo_vdp2_malloc(JO_VDP2_LINE_COLOR_TABLE, sizeof(unsigned short))) == JO_NULL)
    {
#ifdef JO_DEBUG
        jo_core_error("Out of VDP2 memory");
#endif
        return (false);
    }
    *__jo_vdp2_line_color = color & JO_VDP2_LINE_COLOR_MASK;
    jo_vdp2_set_line_color_table(__jo_vdp2_line_color, false);
    return (true);
}

static unsigned short                   jo_vdp2_line_color_bits(const jo_scroll_screen screens)
{
    return ((unsigned short)((screens & JO_VDP2_LNCLEN_SCREENS_MASK) | (screens & JO_SPRITE_SCREEN ? JO_VDP2_LNCLEN_SPRITE : 0)));
}

void                                    jo_vdp2_enable_line_color(const jo_scroll_screen screens)
{
    unsigned short                      bits;

    bits = jo_vdp2_line_color_bits(screens);
    JO_VDP2_SET_BITS(JO_VDP2_LNCLEN, bits, bits);
}

void                                    jo_vdp2_disable_line_color(const jo_scroll_screen screens)
{
    JO_VDP2_SET_BITS(JO_VDP2_LNCLEN, jo_vdp2_line_color_bits(screens), 0);
}

void                                    jo_vdp2_enable_shadow(const jo_scroll_screen screens)
{
    JO_VDP2_SET_BITS(JO_VDP2_SDCTL, JO_VDP2_SDCTL_SCREENS_MASK, screens & JO_VDP2_SDCTL_SCREENS_MASK);
}

void                                    jo_vdp2_disable_shadow(void)
{
    JO_VDP2_SET_BITS(JO_VDP2_SDCTL, JO_VDP2_SDCTL_SCREENS_MASK, 0);
}

void                                    jo_vdp2_enable_mosaic(const jo_scroll_screen screens, const int width, const int height)
{
    jo_enable_screen_mozaic(screens, (short)width, (short)height);
}

void                                    jo_vdp2_disable_mosaic(void)
{
    jo_disable_all_screen_mozaic();
}

const unsigned short                    *jo_vdp2_get_registers(void)
{
    return (__jo_vdp2_shadow);
}

void                                    jo_vdp2_restore(void)
{
    unsigned int                        sr;
    unsigned int                        i;

    // The VRAM cleared (the backgrounds of the game: their places stay reserved), the font of jo_printf() and the back
    // screen color again
    for (JO_ZERO(i); i < JO_VDP2_VRAM_SIZE; i += 4)
        *(volatile unsigned int *)(JO_VDP2_VRAM + i) = 0;
#ifdef JO_COMPILE_WITH_PRINTF_SUPPORT
    jo_init_nbg0_printf();
#endif
    if (back_color != JO_NULL)
        jo_vdp2_set_back_color(back_color, back_color_value);
    // All the registers again from the values of the engine, at the next VBLANK
    sr = __jo_core_disable_interrupts();
    jo_vdp2_mark_all_dirty();
    __jo_core_restore_interrupts(sr);
}

/*
** Frame buffer: a bitmap of NBG0 in the whole VRAM, drawn by the CPUs
*/

/** @brief The registers of the engine while the frame buffer is shown (given back by jo_vdp2_stop_framebuffer()) */
static unsigned short               __jo_vdp2_framebuffer_saved[JO_VDP2_REG_COUNT];
bool                                __jo_vdp2_framebuffer_on = false;

void                                    *jo_vdp2_start_framebuffer(const bool bits16, const int palette_id, int * const pitch)
{
    unsigned short                      pattern;
    unsigned int                        size;
    unsigned int                        bytes;
    unsigned int                        wide;
    unsigned int                        tall;
    unsigned int                        i;
    unsigned int                        sr;

    // (16 bits: 512 pixels per line, the screens of 320 and 352 pixels only: the high resolution reads 8 bits per pixel
    // at most)
    wide = __jo_screen.width > 512;
    tall = __jo_screen.height > 256;
    if (bits16 && wide)
    {
#ifdef JO_DEBUG
        jo_core_error("16 bits frame buffer: 320 or 352 pixels wide screens only");
#endif
        return (JO_NULL);
    }
    if (!__jo_vdp2_framebuffer_on)
    {
        sr = __jo_core_disable_interrupts();
        for (JO_ZERO(i); i < JO_VDP2_REG_COUNT; ++i)
            __jo_vdp2_framebuffer_saved[i] = __jo_vdp2_shadow[i];
        __jo_core_restore_interrupts(sr);
    }
    __jo_vdp2_framebuffer_on = true;
    // The bitmap (from the start of the VRAM) black first
    bytes = (bits16 ? 1024 : (wide ? 1024 : 512)) * (tall ? 512 : 256);
    for (JO_ZERO(i); i < bytes; i += 4)
        *(volatile unsigned int *)(JO_VDP2_VRAM + i) = 0;
    // The VRAM not split in 2 banks per side (the color RAM mode of the engine kept)
    JO_VDP2_SET(JO_VDP2_RAMCTL, JO_VDP2_GET(JO_VDP2_RAMCTL) & 0x3000);
    // The accesses of NBG0 to each bank: 4 for 16 bits pixels, 2 for 8 bits; the others free for the CPUs (the high
    // resolution has only T0 to T3)
    pattern = bits16 ? 0x4444 : 0x44FF;
    JO_VDP2_SET(JO_VDP2_CYCA0L, pattern);
    JO_VDP2_SET(JO_VDP2_CYCA0U, 0xFFFF);
    JO_VDP2_SET(JO_VDP2_CYCA1L, pattern);
    JO_VDP2_SET(JO_VDP2_CYCA1U, 0xFFFF);
    JO_VDP2_SET(JO_VDP2_CYCB0L, pattern);
    JO_VDP2_SET(JO_VDP2_CYCB0U, 0xFFFF);
    JO_VDP2_SET(JO_VDP2_CYCB1L, pattern);
    JO_VDP2_SET(JO_VDP2_CYCB1U, 0xFFFF);
    // NBG0: a bitmap (512 or 1024 x 256 or 512), 32768 or 256 colors, at the start of the VRAM, not scrolled, not zoomed
    size = bits16 ? (tall ? 1 : 0) : ((wide ? 2 : 0) + (tall ? 1 : 0));
    JO_VDP2_SET(JO_VDP2_CHCTLA, (unsigned short)(((bits16 ? 3 : 1) << 4) | (size << 2) | (1 << 1)));
    JO_VDP2_SET(JO_VDP2_CHCTLB, 0);
    JO_VDP2_SET(JO_VDP2_MPOFN, 0);
    JO_VDP2_SET(JO_VDP2_SCXIN0, 0);
    JO_VDP2_SET(JO_VDP2_SCXDN0, 0);
    JO_VDP2_SET(JO_VDP2_SCYIN0, 0);
    JO_VDP2_SET(JO_VDP2_SCYDN0, 0);
    JO_VDP2_SET(JO_VDP2_ZMXIN0, 1);
    JO_VDP2_SET(JO_VDP2_ZMXDN0, 0);
    JO_VDP2_SET(JO_VDP2_ZMYIN0, 1);
    JO_VDP2_SET(JO_VDP2_ZMYDN0, 0);
    JO_VDP2_SET(JO_VDP2_ZMCTL, 0);
    JO_VDP2_SET(JO_VDP2_SCRCTL, 0);
    JO_VDP2_SET(JO_VDP2_MZCTL, 0);
    JO_VDP2_SET(JO_VDP2_WCTLA, 0);
    // (8 bits: the palette of the color RAM)
    JO_VDP2_SET(JO_VDP2_CRAOFA, 0);
    JO_VDP2_SET(JO_VDP2_BMPNA, bits16 ? 0 : (unsigned short)(palette_id & JO_VDP2_BMPN_PALETTE_MASK));
    // No color calculation, color offset or special function on NBG0; NBG0 at the priority 1 (the sprites of the VDP1
    // over it: jo_vdp2_set_sprite_priorities(0, 0, 0, 0) hides them)
    JO_VDP2_SET_BITS(JO_VDP2_CCCTL, 0x0001, 0);
    JO_VDP2_SET_BITS(JO_VDP2_CLOFEN, 0x0001, 0);
    JO_VDP2_SET_BITS(JO_VDP2_SFCCMD, 0x0003, 0);
    JO_VDP2_SET(JO_VDP2_PRINA, 1);
    JO_VDP2_SET(JO_VDP2_PRINB, 0);
    JO_VDP2_SET(JO_VDP2_PRIR, 0);
    // NBG0 alone, its color 0 not transparent (the bitmap covers the screen)
    JO_VDP2_SET(JO_VDP2_BGON, 0x0101);
    if (pitch != JO_NULL)
        *pitch = (int)(bytes / (tall ? 512 : 256));
    return ((void *)JO_VDP2_VRAM);
}

void                                    jo_vdp2_stop_framebuffer(void)
{
    unsigned int                        sr;
    unsigned int                        i;

    if (!__jo_vdp2_framebuffer_on)
        return;
    sr = __jo_core_disable_interrupts();
    for (JO_ZERO(i); i < JO_VDP2_REG_COUNT; ++i)
        __jo_vdp2_shadow[i] = __jo_vdp2_framebuffer_saved[i];
    __jo_core_restore_interrupts(sr);
    __jo_vdp2_framebuffer_on = false;
    jo_vdp2_restore();
}

void                                    jo_vdp2_set_hires_sprite_mode(const jo_vdp2_hires_sprite_mode mode)
{
    static const unsigned char          types[3] = {0xF, 0xE, 0xD};

    __jo_vdp2_hires_sprite_type = types[mode];
    jo_vdp2_set_tv_mode();
}

void                                    jo_vdp2_set_sprite_priorities(const unsigned char p0, const unsigned char p1,
                                                                      const unsigned char p2, const unsigned char p3)
{
    JO_VDP2_SET(JO_VDP2_PRISA, JO_VDP2_PRIORITY_PAIR(p1, p0));
    JO_VDP2_SET(JO_VDP2_PRISB, JO_VDP2_PRIORITY_PAIR(p3, p2));
}

void                                    jo_vdp2_set_sprite_fine_blend(const bool fine)
{
    __jo_vdp2_sprite_type = fine ? JO_VDP2_SPCTL_TYPE_2 : JO_VDP2_SPCTL_TYPE_3;
    if (!__jo_screen.hires)
        JO_VDP2_SET_BITS(JO_VDP2_SPCTL, JO_VDP2_SPCTL_TYPE_MASK, __jo_vdp2_sprite_type);
}

void                                    jo_vdp2_set_sprite_blend_ratio(const int index, const unsigned char ratio)
{
    const unsigned short                r = (unsigned short)JO_MIN(ratio, JO_VDP2_BLEND_RATIO_MAX);

    if (index < 0 || index >= JO_VDP2_SPRITE_FINE_RATIOS)
        return;
    // (through the copy of the registers: a register written directly was written over by the copy at the VBLANK)
    if (index & 1)
        jo_vdp2_shadow_set_bits(JO_VDP2_REG_INDEX(JO_VDP2_CCRSA) + JO_DIV_BY_2(index), JO_VDP2_COLOR_RATE_HIGH_MASK, r << 8);
    else
        jo_vdp2_shadow_set_bits(JO_VDP2_REG_INDEX(JO_VDP2_CCRSA) + JO_DIV_BY_2(index), JO_VDP2_COLOR_RATE_LOW_MASK, r);
}

void                                    jo_vdp2_set_sprite_blend_ratios(const unsigned char r0, const unsigned char r1,
                                                                        const unsigned char r2, const unsigned char r3)
{
    JO_VDP2_SET(JO_VDP2_CCRSA, (unsigned short)((JO_MIN(r1, JO_VDP2_BLEND_RATIO_MAX) << 8) | JO_MIN(r0, JO_VDP2_BLEND_RATIO_MAX)));
    JO_VDP2_SET(JO_VDP2_CCRSB, (unsigned short)((JO_MIN(r3, JO_VDP2_BLEND_RATIO_MAX) << 8) | JO_MIN(r2, JO_VDP2_BLEND_RATIO_MAX)));
}

void                                    __jo_vdp2_set_screen_mode(void)
{
    bool                                on;

    on = (JO_VDP2_GET(JO_VDP2_TVMD) & JO_VDP2_TVMD_DISPLAY) != 0 || __jo_vdp2_hidden_fields > 0;
    jo_vdp2_set_tv_mode();
    __jo_vdp2_set_tv_display(false);
    if (on)
        __jo_vdp2_hidden_fields = 4;
    if (__jo_vdp2_nbg1_native)
        jo_vdp2_use_nbg1_native_bitmap();
    jo_vdp2_set_window(JO_VDP2_WINDOW_0, 0, 0, __jo_screen.width, __jo_screen.height);
    jo_vdp2_set_window(JO_VDP2_WINDOW_1, 0, 0, __jo_screen.width, __jo_screen.height);
    jo_vdp2_frames_at_next_vblank();
}

void                                    __jo_vdp2_update_tv_mode(void)
{
    bool                                on;

    on = (JO_VDP2_GET(JO_VDP2_TVMD) & JO_VDP2_TVMD_DISPLAY) != 0;
    jo_vdp2_set_tv_mode();
    __jo_vdp2_set_tv_display(on);
}

void                                    jo_core_set_screen_palette(const int palette_id)
{
#ifdef JO_DEBUG
    // (-1: the palette of jo_create_palette() with the color RAM full)
    if (__JO_INDEX_IS_WRONG(palette_id, JO_PALETTE_MAX, "palette id"))
        return;
#endif
    __jo_vdp2_screen_palette = palette_id;
    jo_vdp2_set_tv_mode();
}

/*
██████╗  ██████╗ ████████╗ █████╗ ████████╗██╗ ██████╗ ███╗   ██╗
██╔══██╗██╔═══██╗╚══██╔══╝██╔══██╗╚══██╔══╝██║██╔═══██╗████╗  ██║
██████╔╝██║   ██║   ██║   ███████║   ██║   ██║██║   ██║██╔██╗ ██║
██╔══██╗██║   ██║   ██║   ██╔══██║   ██║   ██║██║   ██║██║╚██╗██║
██║  ██║╚██████╔╝   ██║   ██║  ██║   ██║   ██║╚██████╔╝██║ ╚████║
╚═╝  ╚═╝ ╚═════╝    ╚═╝   ╚═╝  ╚═╝   ╚═╝   ╚═╝ ╚═════╝ ╚═╝  ╚═══╝

RBG0, NBG0 and NBG1 driven by the game (see jo/vdp2.h)
*/

/** @brief RPRCTL: Xst, Yst and KAst of the parameters B read again on the next line */
# define JO_VDP2_RPRCTL_B               (0x0700)
/** @brief The place of KAst in the table of a parameter (32 bits numbers) */
# define JO_VDP2_RPARAM_KAST            (0x54 / 4)
/** @brief KTCTL: a coefficient table of 1 word per coefficient */
# define JO_VDP2_KTCTL_WORDS            ((1 << 1) | JO_VDP2_KTCTL_ENABLE)
/** @brief KTCTL: the coefficients are kx only (mode 1), ky is the one of the parameters */
# define JO_VDP2_KTCTL_COLUMNS          (1 << 2)
/** @brief KTCTL: coefficients of 2 words, with their line colors */
# define JO_VDP2_KTCTL_LINE_COLORS      ((1 << 4) | JO_VDP2_KTCTL_ENABLE)
/** @brief RPMD: the parameters chosen by their window */
# define JO_VDP2_ROTATION_WINDOW        (3)
/** @brief WCTLD: the bits of the window of the rotation parameters */
# define JO_VDP2_WCTLD_ROTATION_MASK    (0x008F)
/** @brief Tables of a line or column effect: the frames waiting and the one displayed */
# define JO_VDP2_EFFECT_TABLES          (JO_VDP2_FRAME_STATES + 1)

/** @brief CHCTLA: a bitmap of 512 x 256 pixels */
# define JO_VDP2_BITMAP_512_256         (1 << 1)

static void                             *__jo_vdp2_rotation_memory = JO_NULL;
/** @brief The line positions of NBG0 and NBG1: their tables, the one of the last frame */
static jo_vdp2_line_position            *__jo_vdp2_line_tables[2] = {JO_NULL, JO_NULL};
static int                              __jo_vdp2_line_table[2] = {0, 0};

/** @brief The back screen color is at the end of the bank A1: the bank taken whole, it goes to the bank B1 */
static void                             jo_vdp2_move_back_color(void)
{
    void                                *memory;

    if (back_color != jo_vdp2_malloc_autosize(JO_VDP2_RAM_BACK_COLOR) || (memory = __jo_vdp2_malloc_try(JO_VDP2_RAM_USER, sizeof(jo_color))) == JO_NULL)
        return;
    back_color = memory;
    if (__jo_vdp2_shadow[JO_VDP2_REG_INDEX(JO_VDP2_BKTAU)] & JO_VDP2_BKTAU_LINE_MODE)
        *(volatile jo_color *)(JO_VDP2_VRAM | jo_vdp2_vram_offset(back_color)) = back_color_value;
    else
        jo_vdp2_set_back_color(back_color, back_color_value);
}

void                                    *jo_vdp2_malloc_bank(const int bank)
{
    void                                *memory;

    memory = __jo_vdp2_malloc_try(bank == 2 ? JO_VDP2_RAM_MAP_RBG0 : JO_VDP2_RAM_BITMAP_NBG1, JO_VDP2_BANK_SIZE);
    if (memory != JO_NULL && jo_vdp2_vram_offset(memory) != (unsigned int)bank * JO_VDP2_BANK_SIZE)
    {
        jo_vdp2_free(memory);
        memory = JO_NULL;
    }
#ifdef JO_DEBUG
    if (memory == JO_NULL)
        jo_core_error("The bank %d of the VDP2 is used", bank);
#endif
    if (memory != JO_NULL && (unsigned int)bank == jo_vdp2_bank_of(JO_VDP2_VRAM_A1 - JO_VDP2_VRAM))
        jo_vdp2_move_back_color();
    return (memory);
}

/** @brief What RBG0 reads in the banks A0, A1, B0 and B1
 *  @param data 0 or JO_VDP2_ROTATION_DATA_xxx, for each bank
 */
static void                             jo_vdp2_set_rotation_banks(const unsigned char data[4])
{
    unsigned int                        bits;
    int                                 bank;

    JO_ZERO(bits);
    for (JO_ZERO(bank); bank < 4; ++bank)
        bits |= (unsigned int)data[bank] << JO_MULT_BY_2(bank);
    JO_VDP2_SET_BITS(JO_VDP2_RAMCTL, 0x00FF, bits);
}

/** @brief The banks of jo_vdp2_enable_rotation_screen() */
static unsigned char                    __jo_vdp2_rotation_banks[4];
/** @brief No bank of depths is read (see jo_vdp2_rotation_show_depth_bank()) */
static bool                             __jo_vdp2_depths_hidden = false;

void                                    jo_vdp2_begin_access(void)
{
    __jo_bus_begin();
}

void                                    jo_vdp2_end_access(void)
{
    __jo_bus_end();
}

void                                    jo_vdp2_rotation_show_depth_bank(const int bank)
{
    unsigned char                       banks[4];
    int                                 i;

    for (JO_ZERO(i); i < 4; ++i)
        banks[i] = __jo_vdp2_rotation_banks[i] == JO_VDP2_ROTATION_DATA_COEFFICIENT && i != bank ? 0 : __jo_vdp2_rotation_banks[i];
    jo_vdp2_set_rotation_banks(banks);
    if (__jo_vdp2_depths_hidden != (bank < 0))
    {
        __jo_vdp2_depths_hidden = bank < 0;
        jo_vdp2_update_cycle_patterns();
    }
}

void                                    jo_vdp2_set_rotation_window(const int window, const jo_vdp2_window_area area)
{
    JO_VDP2_SET_BITS(JO_VDP2_WCTLD, JO_VDP2_WCTLD_ROTATION_MASK, JO_VDP2_WINDOW_ENABLE_BIT(window) |
                     (area == JO_VDP2_WINDOW_SHOW_OUTSIDE ? JO_VDP2_WINDOW_OUTSIDE_BIT(window) : 0));
}

/** @brief The memory of the 2 rotation parameters */
static bool                             jo_vdp2_malloc_rotation_parameters(void)
{
    if (__jo_vdp2_rotation_memory != JO_NULL)
        return (true);
    // (aligned on their size)
    __jo_vdp2_rotation_memory = jo_vdp2_malloc(JO_VDP2_RAM_USER, 4 * JO_VDP2_RPARAM_SIZE);
    if (__jo_vdp2_rotation_memory == JO_NULL)
        return (false);
    rbg0_rtable = (void *)(((unsigned int)__jo_vdp2_rotation_memory + 2 * JO_VDP2_RPARAM_SIZE - 1) & ~(2 * JO_VDP2_RPARAM_SIZE - 1));
    return (true);
}

bool                                    jo_vdp2_enable_rotation_screen(const jo_vdp2_rotation_screen * const screen)
{
    unsigned char                       banks[4] = {0, 0, 0, 0};
    jo_vdp2_screen                      *s;
    unsigned int                        depths;
    unsigned int                        mode;
    unsigned int                        window;

    __jo_switch_to_8bits_mode();
    if (!jo_vdp2_malloc_rotation_parameters())
        return (false);
    jo_vdp2_init_rotation_parameters(rbg0_rtable);
    s = &__jo_vdp2_screens[JO_VDP2_SCREEN_RBG0];
    banks[jo_vdp2_bank_of(jo_vdp2_vram_offset(screen->texture_a))] = JO_VDP2_ROTATION_DATA_CHARACTER;
    if (screen->texture_in_2_banks)
        banks[jo_vdp2_bank_of(jo_vdp2_vram_offset(screen->texture_a)) + 1] = JO_VDP2_ROTATION_DATA_CHARACTER;
    s->bitmap = false;
    if (screen->map != JO_NULL)
    {
        banks[jo_vdp2_bank_of(jo_vdp2_vram_offset(screen->map))] = JO_VDP2_ROTATION_DATA_PATTERN_NAME;
        __jo_vdp2_rotation_pages = screen->map_pages;
        __jo_vdp2_rotation_map[0] = jo_vdp2_vram_offset(screen->map);
        __jo_vdp2_rotation_map[1] = jo_vdp2_vram_offset(screen->map_b != JO_NULL ? screen->map_b : screen->map);
        s->palette = (unsigned char)(screen->colors16 && !screen->long_map ? screen->palette_id : 0);
        jo_vdp2_set_character_mode(JO_VDP2_SCREEN_RBG0, screen->colors16 ? JO_VDP2_COLOR_16 : JO_VDP2_COLOR_256, screen->large_cells);
        jo_vdp2_set_cell(JO_VDP2_SCREEN_RBG0, screen->texture_a, screen->long_map ? 0 : JO_VDP2_PATTERN_1WORD | JO_VDP2_PATTERN_12BIT);
    }
    else
    {
        banks[jo_vdp2_bank_of(jo_vdp2_vram_offset(screen->texture_b))] = JO_VDP2_ROTATION_DATA_CHARACTER;
        s->bitmap = true;
        s->color = JO_VDP2_COLOR_256;
        s->bitmap_size = screen->texture_in_2_banks ? JO_VDP2_BITMAP_HEIGHT_512 : 0;
        jo_vdp2_update_character_registers(JO_VDP2_SCREEN_RBG0);
        JO_VDP2_SET_BITS(JO_VDP2_BMPNB, JO_VDP2_BMPN_PALETTE_MASK, screen->palette_id);
    }
    jo_vdp2_set_plane_size(JO_VDP2_SCREEN_RBG0, 0);
    JO_VDP2_SET_BITS(JO_VDP2_PLSZ, JO_VDP2_PLANE_SIZE_MASK << JO_VDP2_PLSZ_RB_PLANE_SIZE_SHIFT, 0);
    JO_VDP2_SET_BITS(JO_VDP2_PLSZ, JO_VDP2_OVER_MODE_MASK << JO_VDP2_PLSZ_RA_OVER_SHIFT,
                     (screen->not_repeated ? JO_VDP2_OVER_MODE_TRANSPARENT : JO_VDP2_OVER_MODE_REPEAT) << JO_VDP2_PLSZ_RA_OVER_SHIFT);
    // (after the size of the planes, which writes the address of the maps)
    if (screen->map == JO_NULL)
        JO_VDP2_SET(JO_VDP2_MPOFR, (unsigned short)((jo_vdp2_vram_offset(screen->texture_b) / JO_VDP2_BANK_SIZE) << 4 |
                                                    jo_vdp2_vram_offset(screen->texture_a) / JO_VDP2_BANK_SIZE));
    if (screen->depths != JO_NULL)
    {
        // (the unit of KTAOF: 65536 depths)
        depths = jo_vdp2_vram_offset(screen->depths) / (screen->long_depths ? 2 * JO_VDP2_BANK_SIZE : JO_VDP2_BANK_SIZE);
        banks[jo_vdp2_bank_of(jo_vdp2_vram_offset(screen->depths))] = JO_VDP2_ROTATION_DATA_COEFFICIENT;
        if (screen->depths_in_2_banks)
            banks[jo_vdp2_bank_of(jo_vdp2_vram_offset(screen->depths)) + 1] = JO_VDP2_ROTATION_DATA_COEFFICIENT;
        JO_VDP2_SET(JO_VDP2_KTAOF, (unsigned short)(depths << 8 | depths));
        mode = (screen->long_depths ? JO_VDP2_KTCTL_LINE_COLORS : JO_VDP2_KTCTL_WORDS) | (screen->depths_for_columns ? JO_VDP2_KTCTL_COLUMNS : 0);
        JO_VDP2_SET(JO_VDP2_KTCTL, (unsigned short)(mode << 8 | mode));
    }
    else
        JO_VDP2_SET(JO_VDP2_KTCTL, 0);
    jo_memcpy(__jo_vdp2_rotation_banks, banks, sizeof(banks));
    __jo_vdp2_depths_hidden = false;
    jo_vdp2_set_rotation_banks(banks);
    JO_ZERO(window);
    if (screen->split >= JO_VDP2_ROTATION_B_IN_WINDOW_0)
        window = JO_VDP2_WINDOW_ENABLE_BIT(screen->split == JO_VDP2_ROTATION_B_IN_WINDOW_1 ? JO_VDP2_WINDOW_1 : JO_VDP2_WINDOW_0);
    JO_VDP2_SET_BITS(JO_VDP2_WCTLD, JO_VDP2_WCTLD_ROTATION_MASK, window);
    JO_VDP2_SET(JO_VDP2_RPMD, (unsigned short)(window ? JO_VDP2_ROTATION_WINDOW :
                              screen->split == JO_VDP2_ROTATION_B_WITHOUT_DEPTH ? JO_VDP2_ROTATION_COEFFICIENT : JO_VDP2_ROTATION_PARAMETER_A));
    jo_vdp2_update_cycle_patterns();
    return (true);
}

void                                    jo_vdp2_set_rotation_plane_pages(const int parameter, const int pages)
{
    int                                 shift;

    shift = parameter ? JO_VDP2_PLSZ_RB_PLANE_SIZE_SHIFT : JO_MULT_BY_2(JO_VDP2_SCREEN_RBG0);
    // (2 bits: 2 pages side by side, 2 lines of them)
    JO_VDP2_SET_BITS(JO_VDP2_PLSZ, JO_VDP2_PLANE_SIZE_MASK << shift, (unsigned int)(pages - 1) << shift);
}

void                                    jo_vdp2_set_rotation_planes(const int parameter, const unsigned short * const pages[JO_VDP2_ROTATION_PLANES])
{
    unsigned int                        scale;
    unsigned int                        low;
    unsigned int                        high;
    int                                 i;

    scale = jo_vdp2_page_scale(&__jo_vdp2_screens[JO_VDP2_SCREEN_RBG0]);
    for (JO_ZERO(i); i < JO_VDP2_ROTATION_PLANES / 2; ++i)
    {
        low = jo_vdp2_page_number(jo_vdp2_vram_offset(pages[2 * i]), scale) & JO_VDP2_MAP_ADDRESS_MASK;
        high = jo_vdp2_page_number(jo_vdp2_vram_offset(pages[2 * i + 1]), scale) & JO_VDP2_MAP_ADDRESS_MASK;
        jo_vdp2_shadow_set((parameter ? JO_VDP2_REG_INDEX(JO_VDP2_MPABRB) : JO_VDP2_REG_INDEX(JO_VDP2_MPABRA)) + i, (unsigned short)(high << 8 | low));
    }
}

bool                                    jo_vdp2_enable_frame_buffer_rotation(void)
{
    if (__jo_screen.hires || !jo_vdp2_malloc_rotation_parameters())
        return (false);
    jo_vdp2_init_rotation_parameters(rbg0_rtable);
    __jo_vdp1_set_rotation(true);
    return (true);
}

void                                    jo_vdp2_disable_frame_buffer_rotation(void)
{
    __jo_vdp1_set_rotation(false);
}

void                                    jo_vdp2_rotate_frame_buffer(const jo_angle angle, const jo_fixed step, const int x, const int y,
                                                                    const jo_fixed move_x, const jo_fixed move_y)
{
    jo_vdp2_rotation_parameter          *p;
    jo_fixed                            sine;
    jo_fixed                            cosine;

    p = &__jo_vdp2_rparams[0];
    jo_sincos_angle(angle, &sine, &cosine);
    sine = jo_fixed_mult(sine, step);
    cosine = jo_fixed_mult(cosine, step);
    p->dx = cosine;
    p->dy = sine;
    p->dxst = -sine;
    p->dyst = __jo_screen.interlace ? 2 * cosine : cosine;
    if (__jo_screen.interlace)
        p->dxst = -2 * sine;
    p->xst = JO_INT_TO_FIXED(x) - x * cosine + y * sine - move_x;
    p->yst = JO_INT_TO_FIXED(y) - x * sine - y * cosine - move_y;
    jo_vdp2_rparams_changed();
}

void                                    __jo_vdp2_commit_in_vblank(void)
{
    jo_vdp2_commit();
    jo_vdp2_rotation_vblank();
}

/** @brief RAMCTL: what RBG0 reads in the 4 banks */
# define JO_VDP2_RAMCTL_ROTATION_BANKS      (0xFF)

void                                    __jo_vdp2_release_rotation_banks(const bool released)
{
    static unsigned short               saved = 0;

    if (released)
        saved = JO_VDP2_GET(JO_VDP2_RAMCTL) & JO_VDP2_RAMCTL_ROTATION_BANKS;
    JO_VDP2_SET_BITS(JO_VDP2_RAMCTL, JO_VDP2_RAMCTL_ROTATION_BANKS, released ? 0 : saved);
    jo_vdp2_update_cycle_patterns();
}

jo_fixed                                jo_vdp2_fit_frame_buffer(const jo_angle angle)
{
    jo_fixed                            sine;
    jo_fixed                            cosine;
    jo_fixed                            scale_x;
    jo_fixed                            scale_y;
    int                                 width;
    int                                 height;

    jo_sincos_angle(angle, &sine, &cosine);
    sine = JO_ABS(sine);
    cosine = JO_ABS(cosine);
    // (a pixel of margin)
    width = __jo_screen.width_2;
    height = __jo_screen.height_2;
    scale_x = jo_fixed_div(JO_INT_TO_FIXED(width - 1), width * cosine + height * sine);
    scale_y = jo_fixed_div(JO_INT_TO_FIXED(height - 1), height * cosine + width * sine);
    return (JO_MIN(scale_x, scale_y));
}

void                                    jo_vdp2_disable_rotation_screen(void)
{
    static const unsigned char          banks[4] = {JO_VDP2_ROTATION_DATA_CHARACTER, JO_VDP2_ROTATION_DATA_COEFFICIENT,
                                                    JO_VDP2_ROTATION_DATA_PATTERN_NAME, 0};
    bool                                was;

    if (__jo_vdp2_rotation_memory == JO_NULL)
        return;
    // (the VDP2 reads the parameters until the registers are written: now)
    was = jo_vdp2_now_begin();
    JO_REMOVE_FLAG(screen_flags, JO_RBG0_SCREEN);
    jo_vdp2_set_displayed_screens(screen_flags);
    JO_VDP2_SET(JO_VDP2_RPMD, JO_VDP2_ROTATION_PARAMETER_A);
    JO_VDP2_SET_BITS(JO_VDP2_WCTLD, JO_VDP2_WCTLD_ROTATION_MASK, 0);
    jo_vdp2_set_rotation_banks(banks);
    __jo_vdp2_rotation_pages = 1;
    __jo_vdp2_screens[JO_VDP2_SCREEN_RBG0].palette = 0;
    jo_vdp2_set_character_mode(JO_VDP2_SCREEN_RBG0, JO_VDP2_COLOR_256, 0);
    jo_vdp2_now_end(was);
    jo_vdp2_rparams_forget();
    jo_vdp2_free(__jo_vdp2_rotation_memory);
    __jo_vdp2_rotation_memory = JO_NULL;
    rbg0_rtable = JO_NULL;
}

void                                    jo_vdp2_set_rotation(const jo_vdp2_rotation_parameter * const a, const jo_vdp2_rotation_parameter * const b)
{
    if (a != JO_NULL)
        __jo_vdp2_rparams[0] = *a;
    if (b != JO_NULL)
        __jo_vdp2_rparams[1] = *b;
    jo_vdp2_rparams_changed();
}

unsigned int                            jo_vdp2_get_frame(void)
{
    return (__jo_vdp1_frame_tag());
}

bool                                    jo_vdp2_is_frame_displayed(const unsigned int frame)
{
    return ((int)(__jo_vdp2_applied_frame_tag() - frame) >= 0);
}

void                                    jo_vdp2_change_rotation_b(const jo_fixed xst, const jo_fixed yst, const unsigned int kast)
{
    volatile unsigned int               *table;

#ifdef JO_PC
    // (the picture is made at once, at the VBLANK: the program never runs between 2 lines of it. The first values for all of them)
    (void)table;
    (void)xst;
    (void)yst;
    (void)kast;
#else
    table = (volatile unsigned int *)(JO_VDP2_VRAM + __jo_vdp2_rparams_offset + JO_VDP2_RPARAM_SIZE);
    table[0] = (unsigned int)xst;
    table[1] = (unsigned int)yst;
    table[JO_VDP2_RPARAM_KAST] = kast;
    // (at once: the register reads the table on the next line, then goes back to 0)
    JO_VDP2_RPRCTL = JO_VDP2_RPRCTL_B;
#endif
}

void                                    jo_vdp2_rotation_init(jo_vdp2_rotation_parameter * const p, const int center_x, const int center_y, const int focal)
{
    jo_vdp2_set_default_rotation_parameter(p, 0);
    p->px = p->cx = (short)center_x;
    p->py = p->cy = (short)center_y;
    p->pz = p->cz = (short)focal;
    p->mx = -center_x * JO_FIXED_1;
    p->my = -center_y * JO_FIXED_1;
}

#ifdef JO_DEBUG
/** @brief The numbers of the matrix of the VDP2 have 3 bits and a sign before the point: a bigger one jumps to the other end */
static bool                             jo_vdp2_is_axis_too_long(const jo_vector_fixed * const axis)
{
    return (axis->x < -JO_INT_TO_FIXED(8) || axis->x >= JO_INT_TO_FIXED(8) || axis->y < -JO_INT_TO_FIXED(8) || axis->y >= JO_INT_TO_FIXED(8) ||
            axis->z <= -JO_INT_TO_FIXED(8) || axis->z > JO_INT_TO_FIXED(8));
}
#endif

void                                    jo_vdp2_rotation_set_axes(jo_vdp2_rotation_parameter * const p, const jo_vector_fixed * const column,
                                                                  const jo_vector_fixed * const line, const jo_fixed eye_column, const jo_fixed eye_line)
{
#ifdef JO_DEBUG
    if (jo_vdp2_is_axis_too_long(column) || jo_vdp2_is_axis_too_long(line))
        jo_core_error("A number of the matrix is out of -8 to 7.99: smaller axes with bigger depths");
#endif
    p->matrix[0] = column->x;
    p->matrix[1] = column->y;
    p->matrix[2] = -column->z;
    p->matrix[3] = line->x;
    p->matrix[4] = line->y;
    p->matrix[5] = -line->z;
    p->mx = eye_column - p->cx * JO_FIXED_1;
    p->my = eye_line - p->cy * JO_FIXED_1;
}

void                                    jo_vdp2_rotation_set_depths(jo_vdp2_rotation_parameter * const p, const unsigned short * const depths,
                                                                    const int line_step, const jo_fixed pixel_step)
{
    p->kast = ((jo_vdp2_vram_offset(depths) & (JO_VDP2_BANK_SIZE - 1)) >> 1) << 16;
    p->dkast = (unsigned int)line_step << 16;
    p->dkax = (unsigned int)pixel_step;
}

void                                    jo_vdp2_rotation_set_long_depths(jo_vdp2_rotation_parameter * const p, const unsigned int * const depths,
                                                                         const int line_step, const jo_fixed pixel_step)
{
    p->kast = ((jo_vdp2_vram_offset(depths) & (2 * JO_VDP2_BANK_SIZE - 1)) >> 2) << 16;
    p->dkast = (unsigned int)line_step << 16;
    p->dkax = (unsigned int)pixel_step;
}

/** @brief The number of a normal scroll screen (JO_VDP2_SCREEN_xxx) */
static  __jo_force_inline int           jo_vdp2_screen_number(const jo_scroll_screen screen)
{
    return (screen == JO_NBG0_SCREEN ? JO_VDP2_SCREEN_NBG0 : screen == JO_NBG1_SCREEN ? JO_VDP2_SCREEN_NBG1 :
            screen == JO_NBG2_SCREEN ? JO_VDP2_SCREEN_NBG2 : JO_VDP2_SCREEN_NBG3);
}

void                                    jo_vdp2_set_screen_cells(const jo_scroll_screen screen, const void * const cells, const unsigned short * const maps[4],
                                                                 const bool colors16, const int palette_id)
{
    jo_vdp2_screen                      *s;
    int                                 n;
    int                                 i;

    n = jo_vdp2_screen_number(screen);
    if (n == JO_VDP2_SCREEN_NBG1)
        __jo_switch_to_8bits_mode();
    s = &__jo_vdp2_screens[n];
    s->palette = (unsigned char)(colors16 ? palette_id : 0);
    for (JO_ZERO(i); i < 4; ++i)
        s->map[i] = jo_vdp2_vram_offset(maps[i]);
    jo_vdp2_set_character_mode(n, colors16 ? JO_VDP2_COLOR_16 : JO_VDP2_COLOR_256, 0);
    jo_vdp2_set_cell(n, cells, JO_VDP2_PATTERN_1WORD | JO_VDP2_PATTERN_12BIT);
    jo_vdp2_set_plane_size(n, 0);
}

void                                    jo_vdp2_set_screen_bitmap(const jo_scroll_screen screen, const void * const bitmap, const bool colors16, const int palette_id)
{
    int                                 n;

    n = jo_vdp2_screen_number(screen);
    if (n == JO_VDP2_SCREEN_NBG1)
        __jo_switch_to_8bits_mode();
    jo_vdp2_set_bitmap(n, colors16 ? JO_VDP2_COLOR_16 : JO_VDP2_COLOR_256, JO_VDP2_BITMAP_512_256, bitmap);
    JO_VDP2_SET_BITS(JO_VDP2_BMPNA, JO_VDP2_BMPN_PALETTE_MASK << JO_MULT_BY_8(n), palette_id << JO_MULT_BY_8(n));
}

void                                    jo_vdp2_move_printf_to_nbg2(void)
{
    __jo_vdp2_screens[JO_VDP2_SCREEN_NBG2] = __jo_vdp2_screens[JO_VDP2_SCREEN_NBG0];
    jo_vdp2_set_character_mode(JO_VDP2_SCREEN_NBG2, __jo_vdp2_screens[JO_VDP2_SCREEN_NBG0].color, 0);
    jo_vdp2_set_plane_size(JO_VDP2_SCREEN_NBG2, 0);
    __jo_vdp2_set_priority(JO_NBG2_SCREEN, __jo_vdp2_get_priority(JO_NBG0_SCREEN));
}

/** @brief The registers of the screens NBG0 and NBG1 for their lines */
static void                             jo_vdp2_update_line_mode(const int n, const unsigned int mode, const jo_fixed max_zoom)
{
    JO_VDP2_SET_BITS(JO_VDP2_SCRCTL, JO_VDP2_SCRCTL_NBG0_MASK << JO_MULT_BY_8(n), mode << JO_MULT_BY_8(n));
    if (__jo_vdp2_screens[n].line_zoom == max_zoom)
        return;
    __jo_vdp2_screens[n].line_zoom = max_zoom;
    jo_vdp2_set_zoom(n, __jo_vdp2_screens[n].zoom_x, __jo_vdp2_screens[n].zoom_y);
}

bool                                    jo_vdp2_set_line_positions(const jo_scroll_screen screen, const jo_vdp2_line_position * const lines, const int count,
                                                                   const jo_fixed max_zoom)
{
    jo_vdp2_line_position               *table;
    bool                                was;
    int                                 n;

    n = jo_vdp2_screen_number(screen);
    if (n > JO_VDP2_SCREEN_NBG1)
        return (false);
    if (lines == JO_NULL)
    {
        if (__jo_vdp2_line_tables[n] == JO_NULL)
            return (true);
        // (the VDP2 stops reading the table before it is freed)
        was = jo_vdp2_now_begin();
        jo_vdp2_update_line_mode(n, 0, 0);
        jo_vdp2_now_end(was);
        jo_vdp2_free(__jo_vdp2_line_tables[n]);
        __jo_vdp2_line_tables[n] = JO_NULL;
        return (true);
    }
    if (__jo_vdp2_line_tables[n] == JO_NULL)
    {
        __jo_vdp2_line_tables[n] = (jo_vdp2_line_position *)jo_vdp2_malloc(JO_VDP2_RAM_LINE_SCROLL, JO_VDP2_EFFECT_TABLES * JO_VDP2_LINE_POSITIONS * sizeof(*lines));
        if (__jo_vdp2_line_tables[n] == JO_NULL)
            return (false);
        jo_dma_fill32(__jo_vdp2_line_tables[n], 0, JO_VDP2_EFFECT_TABLES * JO_VDP2_LINE_POSITIONS * sizeof(*lines));
    }
    if (++__jo_vdp2_line_table[n] >= JO_VDP2_EFFECT_TABLES)
        JO_ZERO(__jo_vdp2_line_table[n]);
    table = __jo_vdp2_line_tables[n] + __jo_vdp2_line_table[n] * JO_VDP2_LINE_POSITIONS;
    jo_memcpy(table, lines, (unsigned int)JO_CLAMP(count, 0, JO_VDP2_LINE_POSITIONS) * sizeof(*lines));
    jo_vdp2_set_line_scroll_table(n, table);
    jo_vdp2_update_line_mode(n, JO_VDP2_LINE_SCROLL_HORIZONTAL | JO_VDP2_LINE_SCROLL_VERTICAL | JO_VDP2_LINE_ZOOM, max_zoom);
    return (true);
}

bool                                    jo_vdp2_set_column_scroll(const int * const columns, const int count)
{
    unsigned int                        offset;
    int                                 *table;
    bool                                was;

    if (columns == JO_NULL)
    {
        if (nbg0_column_tables == JO_NULL)
            return (true);
        table = nbg0_column_tables;
        nbg0_column_tables = JO_NULL;
        was = jo_vdp2_now_begin();
        JO_VDP2_SET_BITS(JO_VDP2_SCRCTL, JO_VDP2_SCRCTL_VERTICAL_CELL_SCROLL, 0);
        jo_vdp2_update_cycle_patterns();
        jo_vdp2_now_end(was);
        jo_vdp2_free(table);
        return (true);
    }
    if (nbg0_column_tables == JO_NULL)
    {
        nbg0_column_tables = (int *)jo_vdp2_malloc(JO_VDP2_RAM_USER, JO_VDP2_EFFECT_TABLES * JO_VDP2_COLUMNS * sizeof(int));
        if (nbg0_column_tables == JO_NULL)
            return (false);
        jo_dma_fill32(nbg0_column_tables, 0, JO_VDP2_EFFECT_TABLES * JO_VDP2_COLUMNS * sizeof(int));
        jo_vdp2_update_cycle_patterns();
    }
    if (++nbg0_column_table >= JO_VDP2_EFFECT_TABLES)
        JO_ZERO(nbg0_column_table);
    table = nbg0_column_tables + nbg0_column_table * JO_VDP2_COLUMNS;
    jo_memcpy(table, columns, (unsigned int)JO_CLAMP(count, 0, JO_VDP2_COLUMNS) * sizeof(*columns));
    offset = jo_vdp2_vram_offset(table) >> 1;
    JO_VDP2_SET(JO_VDP2_VCSTAU, (offset >> 16) & 0x7);
    JO_VDP2_SET(JO_VDP2_VCSTAL, offset & JO_VDP2_TABLE_ADDRESS_LOW_MASK);
    JO_VDP2_SET_BITS(JO_VDP2_SCRCTL, JO_VDP2_SCRCTL_VERTICAL_CELL_SCROLL, JO_VDP2_SCRCTL_VERTICAL_CELL_SCROLL);
    return (true);
}

/** @brief A page of a map: cells of a side; a cell of 256 colors */
# define JO_VDP2_PAGE_CELLS             (64)
# define JO_VDP2_CELL_256_BYTES         (64)

unsigned short                          *jo_vdp2_show_cells(const jo_scroll_screen screen, const void * const cells, const int count,
                                                            const unsigned short * const numbers, const int width, const int height, const int palette_id)
{
    const unsigned short                *pages[4];
    unsigned short                      *map;
    unsigned short                      *line;
    char                                *vram;
    int                                 x;
    int                                 y;

    vram = (char *)jo_vdp2_malloc(JO_VDP2_RAM_CELL_NBG2, (unsigned int)count * JO_VDP2_CELL_256_BYTES);
    map = (unsigned short *)jo_vdp2_malloc(JO_VDP2_RAM_MAP_NBG2, JO_VDP2_PAGE_CELLS * JO_VDP2_PAGE_CELLS * sizeof(*map));
    if (vram == JO_NULL || map == JO_NULL)
        return (JO_NULL);
    jo_dma_copy(cells, vram, (unsigned int)count * JO_VDP2_CELL_256_BYTES);
    line = map;
    for (JO_ZERO(y); y < JO_VDP2_PAGE_CELLS; ++y)
    {
        for (JO_ZERO(x); x < JO_VDP2_PAGE_CELLS; ++x)
            line[x] = jo_vdp2_map_entry(vram + (x >= width || y >= height ? 0 : numbers == JO_NULL ? y * width + x : numbers[y * width + x]) * JO_VDP2_CELL_256_BYTES, palette_id);
        line += JO_VDP2_PAGE_CELLS;
    }
    for (JO_ZERO(x); x < JO_COUNT_OF(pages); ++x)
        pages[x] = map;
    jo_vdp2_set_screen_cells(screen, vram, pages, false, palette_id);
    return (map);
}

void                                    jo_vdp2_rotation_set_picture(jo_vdp2_rotation_parameter * const p, const jo_angle angle, const jo_fixed step,
                                                                     const jo_fixed column, const jo_fixed line)
{
    jo_vector_fixed                     right;
    jo_vector_fixed                     down;
    jo_fixed                            sine;
    jo_fixed                            cosine;

    jo_sincos_angle(angle, &sine, &cosine);
    right.x = down.y = jo_fixed_mult(cosine, step);
    down.x = jo_fixed_mult(sine, step);
    right.y = -down.x;
    right.z = down.z = 0;
    jo_vdp2_rotation_set_axes(p, &right, &down, column, line);
}

void                                    jo_vdp2_rotation_set_ground(jo_vdp2_rotation_parameter * const p, const jo_angle yaw, const jo_fixed right,
                                                                    const jo_fixed down, const jo_fixed forward, const jo_fixed column, const jo_fixed line)
{
    jo_vector_fixed                     across;
    jo_vector_fixed                     along;
    jo_fixed                            sine;
    jo_fixed                            cosine;

    jo_sincos_angle(yaw, &sine, &cosine);
    across.x = jo_fixed_mult(cosine, right);
    across.y = jo_fixed_mult(sine, down);
    across.z = jo_fixed_mult(sine, forward);
    along.x = -jo_fixed_mult(sine, right);
    along.y = jo_fixed_mult(cosine, down);
    along.z = jo_fixed_mult(cosine, forward);
    jo_vdp2_rotation_set_axes(p, &across, &along, column, line);
}

/** @brief The colors of the depths (its second half: a multiple of 128 in the color RAM) */
static jo_palette                       depth_palette = {0};
/** @brief The light of jo_vdp2_set_depth_light() that these colors are, or JO_VDP2_NO_DEPTH_LIGHT */
# define JO_VDP2_NO_DEPTH_LIGHT         (-1)
static int                              depth_light = JO_VDP2_NO_DEPTH_LIGHT;

bool                                    jo_vdp2_set_depth_colors(const jo_color * const colors)
{
    if (depth_palette.data == JO_NULL)
    {
        jo_create_palette(&depth_palette);
        if (depth_palette.data == JO_NULL || !jo_vdp2_set_line_color((unsigned short)(depth_palette.id * (JO_PALETTE_MAX_COLORS + 1) + JO_VDP2_DEPTH_COLORS)))
            return (false);
    }
    depth_light = JO_VDP2_NO_DEPTH_LIGHT;
    jo_palette_set_colors(&depth_palette, JO_VDP2_DEPTH_COLORS, colors, JO_VDP2_DEPTH_COLORS);
    jo_vdp2_enable_line_color(JO_RBG0_SCREEN);
    jo_vdp2_set_blend_mode(JO_VDP2_BLEND_ADD);
    jo_vdp2_enable_blend(JO_RBG0_SCREEN, 0);
    return (true);
}

bool                                    jo_vdp2_set_depth_light(const int red, const int green, const int blue)
{
    jo_color                            colors[JO_VDP2_DEPTH_COLORS];
    int                                 light;
    int                                 i;

    light = red << 16 | green << 8 | blue;
    if (light == depth_light)
        return (true);
    for (JO_ZERO(i); i < JO_VDP2_DEPTH_COLORS; ++i)
        colors[i] = JO_COLOR_RGB(i * red / (JO_VDP2_DEPTH_COLORS - 1), i * green / (JO_VDP2_DEPTH_COLORS - 1), i * blue / (JO_VDP2_DEPTH_COLORS - 1));
    if (!jo_vdp2_set_depth_colors(colors))
        return (false);
    depth_light = light;
    return (true);
}

/** @brief NBG0 (jo_printf()) before RBG1, which takes its registers */
static jo_vdp2_screen                   __jo_vdp2_pair_nbg0;

/** @brief The cells and the pages (4 x 4) of RBG1
 *  @return The bank of its pages for MPOFR
 */
static unsigned int                     jo_vdp2_set_pair_back(const jo_vdp2_rotation_plane * const plane)
{
    unsigned int                        size;
    unsigned int                        page;
    int                                 i;

    __jo_vdp2_screens[JO_VDP2_SCREEN_NBG0].palette = (unsigned char)(plane->colors16 ? plane->palette_id : 0);
    jo_vdp2_set_character_mode(JO_VDP2_SCREEN_NBG0, plane->colors16 ? JO_VDP2_COLOR_16 : JO_VDP2_COLOR_256, plane->large_cells);
    jo_vdp2_set_cell(JO_VDP2_SCREEN_NBG0, plane->cells, JO_VDP2_PATTERN_1WORD | JO_VDP2_PATTERN_12BIT);
    jo_vdp2_set_plane_size(JO_VDP2_SCREEN_NBG0, 0);
    size = plane->large_cells ? JO_VDP2_PAGE_CELLS * JO_VDP2_PAGE_CELLS / 2 : JO_VDP2_PAGE_CELLS * JO_VDP2_PAGE_CELLS * 2;
    for (JO_ZERO(i); i < JO_COUNT_OF(plane->pages); i += 2)
    {
        page = jo_vdp2_vram_offset(plane->pages[i]) / size;
        jo_vdp2_shadow_set(JO_VDP2_REG_INDEX(JO_VDP2_MPABRB) + i / 2, (unsigned short)(((jo_vdp2_vram_offset(plane->pages[i + 1]) / size &
                                                                                          JO_VDP2_MAP_ADDRESS_MASK) << 8) | (page & JO_VDP2_MAP_ADDRESS_MASK)));
    }
    return (page >> 6);
}

bool                                    jo_vdp2_enable_rotation_pair(const unsigned char * const picture, const int palette_id,
                                                                     const jo_vdp2_rotation_plane * const back)
{
    unsigned char                       banks[4] = {JO_VDP2_ROTATION_DATA_CHARACTER, JO_VDP2_ROTATION_DATA_COEFFICIENT, 0, 0};
    jo_vdp2_screen                      *s;

#ifdef JO_DEBUG
    if (jo_vdp2_bank_of(jo_vdp2_vram_offset(picture)) != JO_VDP2_PAIR_PICTURE_BANK ||
        jo_vdp2_bank_of(jo_vdp2_vram_offset(back->cells)) != JO_VDP2_PAIR_BACK_CELLS_BANK ||
        jo_vdp2_bank_of(jo_vdp2_vram_offset(back->pages[0])) != JO_VDP2_PAIR_BACK_MAP_BANK)
    {
        jo_core_error("Wrong banks (see jo_vdp2_enable_rotation_pair())");
        return (false);
    }
#else
    JO_UNUSED_ARG(picture);
#endif
    if (__jo_vdp2_pair_depths == JO_NULL)
        __jo_vdp2_pair_depths = (jo_vdp2_pair_depths *)jo_vdp2_malloc_bank(JO_VDP2_PAIR_DEPTHS_BANK);
    if (__jo_vdp2_pair_tables == JO_NULL)
        __jo_vdp2_pair_tables = (jo_vdp2_pair_columns *)jo_malloc(JO_VDP2_PAIR_TABLES * sizeof(*__jo_vdp2_pair_tables));
    if (__jo_vdp2_pair_depths == JO_NULL || __jo_vdp2_pair_tables == JO_NULL || !jo_vdp2_malloc_rotation_parameters())
        return (false);
    jo_dma_fill32(__jo_vdp2_pair_depths, JO_VDP2_NO_LONG_DEPTH, sizeof(*__jo_vdp2_pair_depths));
    jo_vdp2_init_rotation_parameters(rbg0_rtable);
    if (!__jo_vdp2_rotation_pair)
        __jo_vdp2_pair_nbg0 = __jo_vdp2_screens[JO_VDP2_SCREEN_NBG0];
    s = &__jo_vdp2_screens[JO_VDP2_SCREEN_RBG0];
    s->bitmap = true;
    s->color = JO_VDP2_COLOR_256;
    JO_ZERO(s->bitmap_size);
    jo_vdp2_update_character_registers(JO_VDP2_SCREEN_RBG0);
    JO_VDP2_SET_BITS(JO_VDP2_BMPNB, JO_VDP2_BMPN_PALETTE_MASK, palette_id);
    JO_VDP2_SET_BITS(JO_VDP2_PLSZ, JO_VDP2_PLANE_SIZE_MASK << JO_VDP2_PLSZ_RB_PLANE_SIZE_SHIFT, 0);
    JO_VDP2_SET(JO_VDP2_MPOFR, (unsigned short)(jo_vdp2_set_pair_back(back) << 4 | JO_VDP2_PAIR_PICTURE_BANK));
    JO_VDP2_SET(JO_VDP2_KTAOF, 0);
    JO_VDP2_SET(JO_VDP2_KTCTL, (unsigned short)(JO_VDP2_KTCTL_ENABLE << 8 | JO_VDP2_KTCTL_LINE_COLORS));
    JO_VDP2_SET(JO_VDP2_RPMD, JO_VDP2_ROTATION_PARAMETER_A);
    jo_vdp2_set_rotation_banks(banks);
    __jo_vdp2_rotation_pair = true;
    jo_vdp2_set_displayed_screens(JO_RBG0_SCREEN);
    return (true);
}

void                                    jo_vdp2_disable_rotation_pair(void)
{
    void                                *depths;

    if (!__jo_vdp2_rotation_pair)
        return ;
    __jo_vdp2_rotation_pair = false;
    __jo_vdp2_screens[JO_VDP2_SCREEN_NBG0] = __jo_vdp2_pair_nbg0;
    jo_vdp2_set_character_mode(JO_VDP2_SCREEN_NBG0, __jo_vdp2_pair_nbg0.color, __jo_vdp2_pair_nbg0.char_size);
    jo_vdp2_set_plane_size(JO_VDP2_SCREEN_NBG0, __jo_vdp2_pair_nbg0.plane_size);
    jo_vdp2_set_displayed_screens(screen_flags & ~JO_RBG0_SCREEN);
    // (not copied any more by the VBLANK, then freed)
    depths = __jo_vdp2_pair_depths;
    __jo_vdp2_pair_depths = JO_NULL;
    __jo_vdp2_frame_pair_columns = JO_NULL;
    jo_vdp2_free(depths);
    jo_free(__jo_vdp2_pair_tables);
    __jo_vdp2_pair_tables = JO_NULL;
}

void                                    jo_vdp2_set_pair_columns(const unsigned int * const depths, const int height)
{
    unsigned int                        *middle;
    unsigned int                        depth;
    unsigned int                        step;
    unsigned int                        seen;
    unsigned int                        sr;
    int                                 column;
    int                                 row;

    if (!__jo_vdp2_rotation_pair)
        return ;
    if (++__jo_vdp2_pair_table == JO_VDP2_PAIR_TABLES)
        JO_ZERO(__jo_vdp2_pair_table);
    middle = __jo_vdp2_pair_tables[__jo_vdp2_pair_table][0] + JO_VDP2_PAIR_ROWS / 2;
    for (JO_ZERO(column); column < JO_VDP2_PAIR_COLUMNS; ++column)
    {
        depth = depths[column];
        // (the texels of a row at this depth)
        step = (depth & JO_VDP2_LONG_DEPTH_MASK) * (JO_TV_HEIGHT / JO_VDP2_PAIR_ROWS);
        JO_ZERO(seen);
        for (JO_ZERO(row); row < JO_VDP2_PAIR_ROWS / 2; ++row)
        {
            if (seen >= (unsigned int)JO_INT_TO_FIXED(height))
                depth = JO_VDP2_NO_LONG_DEPTH;
            middle[row] = depth;
            middle[-1 - row] = depth;
            seen += step;
        }
        middle += JO_VDP2_PAIR_ROWS;
    }
    sr = __jo_core_disable_interrupts();
    if (jo_vdp2_in_frame(sr))
        __jo_vdp2_frame_pair_columns = __jo_vdp2_pair_tables[__jo_vdp2_pair_table][0];
    else
        jo_dma_copy(__jo_vdp2_pair_tables[__jo_vdp2_pair_table], __jo_vdp2_pair_depths->columns, sizeof(__jo_vdp2_pair_depths->columns));
    __jo_core_restore_interrupts(sr);
}

void                                    jo_vdp2_set_pair_lines(const unsigned int * const depths)
{
    if (!__jo_vdp2_rotation_pair)
        return ;
    jo_dma_copy(depths, __jo_vdp2_pair_depths->lines, sizeof(__jo_vdp2_pair_depths->lines));
}

void                                    jo_vdp2_set_pair_rotation(jo_vdp2_rotation_parameter * const front, jo_vdp2_rotation_parameter * const back)
{
    if (!__jo_vdp2_rotation_pair)
        return ;
    jo_vdp2_rotation_set_long_depths(front, __jo_vdp2_pair_depths->columns[0], 0, JO_INT_TO_FIXED(JO_VDP2_PAIR_ROWS));
    front->kast += JO_VDP2_PAIR_ROW_MARGIN;
    front->dkast = JO_INT_TO_FIXED(JO_VDP2_PAIR_ROWS) / JO_TV_HEIGHT;
    jo_vdp2_rotation_set_long_depths(back, __jo_vdp2_pair_depths->lines, 1, 0);
    jo_vdp2_set_rotation(front, back);
}

#ifdef JO_COMPILE_WITH_PRINTF_SUPPORT

const unsigned char                     *__jo_vdp2_get_printf_glyph(const char c)
{
    return (&__jo_vdp2_printf_font[JO_MULT_BY_8((int)c)]);
}

#endif

/*
** The registers and the screens for the names of the SGL (see sgl.c)
*/

void                                    __jo_vdp2_write_register_bits(const unsigned int address, const unsigned short mask, const unsigned short value)
{
    jo_vdp2_shadow_set_bits((address - JO_VDP2_REG) >> 1, mask, value);
}

unsigned short                          __jo_vdp2_read_register(const unsigned int address)
{
    return (__jo_vdp2_shadow[(address - JO_VDP2_REG) >> 1]);
}

void                                    __jo_vdp2_set_layer_characters(const int layer, const unsigned char color, const bool big)
{
    jo_vdp2_set_character_mode(layer, color, big ? 1 : 0);
}

void                                    __jo_vdp2_set_layer_cells(const int layer, const void * const cells, const unsigned char palette, const unsigned short pattern)
{
    __jo_vdp2_screens[layer].palette = palette;
    jo_vdp2_set_cell(layer, cells, pattern);
}

void                                    __jo_vdp2_set_layer_plane_size(const int layer, const unsigned char size)
{
    jo_vdp2_set_plane_size(layer, size);
}

void                                    __jo_vdp2_set_layer_maps(const int layer, const void * const maps[4])
{
    unsigned int                        i;

    for (JO_ZERO(i); i < 4; ++i)
        __jo_vdp2_screens[layer].map[i] = jo_vdp2_vram_offset(maps[i]);
    jo_vdp2_update_map_registers(layer);
    jo_vdp2_update_cycle_patterns();
}

void                                    __jo_vdp2_set_layer_bitmap(const int layer, const unsigned char color, const unsigned short size, const void * const bitmap)
{
    unsigned short                      offset;

    if (layer != JO_VDP2_SCREEN_RBG0)
    {
        jo_vdp2_set_bitmap(layer, color, size, bitmap);
        return;
    }
    __jo_vdp2_screens[layer].bitmap = true;
    __jo_vdp2_screens[layer].color = color;
    __jo_vdp2_screens[layer].bitmap_size = size;
    __jo_vdp2_screens[layer].bitmap_addr = jo_vdp2_vram_offset(bitmap);
    jo_vdp2_update_character_registers(layer);
    offset = (unsigned short)(__jo_vdp2_screens[layer].bitmap_addr / JO_VDP2_BANK_SIZE);
    JO_VDP2_SET(JO_VDP2_MPOFR, (unsigned short)(offset << 4 | offset));
    jo_vdp2_update_cycle_patterns();
}

void                                    __jo_vdp2_set_column_scroll_table(void * const table, const bool nbg0, const bool nbg1)
{
    const unsigned int                  offset = jo_vdp2_vram_offset(table) >> 1;

    nbg0_column_tables = nbg0 ? (int *)table : JO_NULL;
    nbg1_vertical_cell_scroll_table = nbg1 ? (int *)table : JO_NULL;
    JO_VDP2_SET(JO_VDP2_VCSTAU, (offset >> 16) & JO_VDP2_TABLE_ADDRESS_HIGH_MASK);
    JO_VDP2_SET(JO_VDP2_VCSTAL, offset & JO_VDP2_TABLE_ADDRESS_LOW_MASK);
    JO_VDP2_SET_BITS(JO_VDP2_SCRCTL, JO_VDP2_SCRCTL_VERTICAL_CELL_SCROLL, nbg0 ? JO_VDP2_SCRCTL_VERTICAL_CELL_SCROLL : 0);
    jo_vdp2_update_cycle_patterns();
}

void                                    __jo_vdp2_set_layer_line_scroll_table(const int layer, const void * const table)
{
    jo_vdp2_set_line_scroll_table(layer, table);
}

void                                    __jo_vdp2_set_rotation_banks(const void * const cells, const unsigned int bitmap_size, const void * const map, const void * const depths)
{
    unsigned short                      banks;
    unsigned int                        bank;
    unsigned int                        last;

    bank = jo_vdp2_bank_of(jo_vdp2_vram_offset(cells));
    last = bitmap_size > 0 ? jo_vdp2_bank_of(jo_vdp2_vram_offset(cells) + bitmap_size - 1) : bank;
    JO_ZERO(banks);
    if (bitmap_size == 0)
        banks = JO_VDP2_RAMCTL_ROTATION_DATA(jo_vdp2_bank_of(jo_vdp2_vram_offset(map)), JO_VDP2_ROTATION_DATA_PATTERN_NAME);
    if (depths != JO_NULL)
        banks |= JO_VDP2_RAMCTL_ROTATION_DATA(jo_vdp2_bank_of(jo_vdp2_vram_offset(depths)), JO_VDP2_ROTATION_DATA_COEFFICIENT);
    for (; bank <= last; ++bank)
        banks |= JO_VDP2_RAMCTL_ROTATION_DATA(bank, JO_VDP2_ROTATION_DATA_CHARACTER);
    JO_VDP2_SET_BITS(JO_VDP2_RAMCTL, JO_VDP2_RAMCTL_ROTATION_BANKS, banks);
    jo_vdp2_update_cycle_patterns();
}

void                                    __jo_vdp2_set_rotation_maps(const int parameter, const unsigned short * const pages[16])
{
    jo_vdp2_set_rotation_map(parameter, pages[0]);
    jo_vdp2_set_rotation_planes(parameter, pages);
}

void                                    __jo_vdp2_set_rotation_table(void * const table)
{
    rbg0_rtable = table;
    jo_vdp2_init_rotation_parameters(table);
}

jo_vdp2_rotation_parameter              *__jo_vdp2_rotation(const int parameter)
{
    return (rbg0_rtable == JO_NULL ? JO_NULL : &__jo_vdp2_rparams[parameter]);
}

void                                    __jo_vdp2_rotation_changed(void)
{
    jo_vdp2_rparams_changed();
}

void                                    __jo_vdp2_fill_depth_table(void * const table)
{
    jo_vdp2_make_coefficient_table(table);
}

void                                    __jo_vdp2_set_depth_table(const int parameter, const void * const table, const unsigned char mode)
{
    const int                           shift = JO_MULT_BY_8(parameter);

    __jo_vdp2_ktable_offset[parameter] = jo_vdp2_vram_offset(table);
    JO_VDP2_SET_BITS(JO_VDP2_KTCTL, (unsigned short)(JO_VDP2_KTCTL_PARAMETER_MASK << shift), (unsigned short)((mode & JO_VDP2_KTCTL_PARAMETER_MASK) << shift));
    JO_VDP2_SET_BITS(JO_VDP2_KTAOF, (unsigned short)(JO_VDP2_KTAOF_MASK << shift),
                     (unsigned short)(JO_VDP2_KTABLE_ADDRESS_OFFSET(__jo_vdp2_ktable_offset[parameter]) << shift));
}

bool                                    __jo_vdp2_invert_axes(const jo_fixed * const matrix, jo_fixed inverse[3][3])
{
    return (jo_vdp2_invert_matrix(matrix, inverse));
}

/*
** END OF FILE
*/
