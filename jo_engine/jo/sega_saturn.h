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
/** @file sega_saturn.h
 *  @author Johannes Fetz
 *
 *  @brief Jo Engine Sega Saturn constants (addresses, memory sizes, etc)
 *  @bug No known bugs.
 */

#ifndef __JO_SEGA_SATURN_H__
# define __JO_SEGA_SATURN_H__

#ifdef __cplusplus
extern "C" {
#endif

/*

-------------------------------------------------|-----------------------------|------------------------------
|  Function        |  Normal Scroll Screen                                     |  Rotation Scroll Screen     |
|                  |-----------------------------|-----------------------------|------------------------------
|                  | NBG0         | NBG1         | NBG2         | NBG3         | RBG0         | RBG1         |
-------------------------------------------------|-----------------------------|------------------------------
| Character Colour | 16 colours   | 16 colours   | 16 colours   | 16 colours   | 16 colours   | 16 colours   |
| Count            | 256 " "      | 256 " "      | 256 " "      | 256 " "      | 256 " "      | 256 " "      |
|                  | 2048 " "     | 2048 " "     |              |              | 2048 " "     | 2048 " "     |
|                  | 32768 " "    | 32768 " "    |              |              | 32768 " "    | 32768 " "    |
|                  | 16770000 " " |              |              |              | 16770000 " " | 16770000 " " |
-------------------------------------------------|-----------------------------|------------------------------
| Character Size   | 1x1 Cells , 2x2 Cells                                                                   |
-------------------------------------------------|-----------------------------|------------------------------
| Pattern Name     | 1 word , 2 words                                                                        |
| Data Size        |                                                                                         |
-------------------------------------------------|-----------------------------|------------------------------
| Plane Size       | 1 H x 1 V 1 Pages ; 2 H x 1 V 1 Pages ; 2 H x 2 V Pages (I don't understand ... )       |
-------------------------------------------------|-----------------------------|------------------------------
| Plane Count      | 4                                                         | 16                          |
-------------------------------------------------|-----------------------------|------------------------------
| Bitmap Possible  | Yes                         | No                          | Yes          | No           |
-------------------------------------------------|-----------------------------|------------------------------
| Bitmap Size      | 512 x 256                   | N/A                         | 512x256      | N/A          |
|                  | 512 x 512                   |                             | 512x512      |              |
|                  | 1024 x 256                  |                             |              |              |
|                  | 1024 x 512                  |                             |              |              |
-------------------------------------------------|-----------------------------|------------------------------
| Scale            | 0.25 x - 256 x              | None                        | Any ?                       |
-------------------------------------------------|-----------------------------|------------------------------
| Rotation         | No                                                        | Yes                         |
-------------------------------------------------|-----------------------------|-----------------------------|
| Linescroll       | Yes                         | No                                                        |
-------------------------------------------------|-----------------------------|------------------------------
| Column Scroll    | Yes                         | No                                                        |
-------------------------------------------------|-----------------------------|------------------------------
| Mosaic           | Yes                                                       | Horizontal Only             |
-------------------------------------------------|-----------------------------|------------------------------
*/

#include "pc.h"

/*
██╗   ██╗██████╗ ██████╗  ██╗
██║   ██║██╔══██╗██╔══██╗███║
██║   ██║██║  ██║██████╔╝╚██║
╚██╗ ██╔╝██║  ██║██╔═══╝  ██║
 ╚████╔╝ ██████╔╝██║      ██║
  ╚═══╝  ╚═════╝ ╚═╝      ╚═╝

*/

/** @brief VDP1 VRAM (512 kilobytes) */
# define JO_VDP1_VRAM               (0x25C00000)
/** @brief VDP1 Frame buffer (256 kilobytes) */
# define JO_VDP1_FB                 (0x25C80000)
/** @brief Width of a line of the VDP1 frame buffer (pixels, 16 bits per pixel), whatever the width of the screen */
# define JO_VDP1_FB_WIDTH           (512)
/** @brief VDP1 I/O register address */
# define JO_VDP1_REG                (0x25D00000)
/** @brief Last VDP1 I/O register address */
# define JO_VDP1_LAST_REG                (0x25D00016)

/** @brief TV mode selection */
# define JO_VDP1_TVMR               (*(volatile unsigned short *)0x25D00000) // 0x0
/** @brief Controls the frame buffer */
# define JO_VDP1_FBCR               (*(volatile unsigned short *)0x25D00002) // 0x0
/** @brief Plot trigger */
# define JO_VDP1_PTMR               (*(volatile unsigned short *)0x25D00004) // 0x2
/** @brief Erase/write color */
# define JO_VDP1_EWDR               (*(volatile unsigned short *)0x25D00006) // 0x0
/** @brief Erase/write upper-left position */
# define JO_VDP1_EWLR               (*(volatile unsigned short *)0x25D00008) // 0x0
/** @brief Erase/write lower-right position */
# define JO_VDP1_EWRR               (*(volatile unsigned short *)0x25D0000A) // 0x58FF
/** @brief Force draw end */
# define JO_VDP1_ENDR               (*(volatile unsigned short *)0x25D0000C) // 0x0
/** @brief Transfer end status */
# define JO_VDP1_EDSR               (*(volatile unsigned short *)0x25D00010) // 0x3
/** @brief Return the last command table processed */
# define JO_VDP1_LOPR               (*(volatile unsigned short *)0x25D00012) // N/A
/** @brief Return the current command table processed */
# define JO_VDP1_COPR               (*(volatile unsigned short *)0x25D00014) // N/A
/** @brief Mode status */
# define JO_VDP1_MODR               (*(volatile unsigned short *)0x25D00016) // 0x1100
/** @brief VDP1 user area size */
# define JO_VDP1_USER_AREA_SIZE             (JO_VDP1_USER_AREA_END_ADDR - (JO_VDP1_VRAM + JO_VDP1_TEXTURE_DEF_BASE_ADDRESS))
/** @brief VDP1 user area end address */
# define JO_VDP1_USER_AREA_END_ADDR         (0x25C7E4F8) // Before the gouraud tables of the sprites (jo_set_gouraud_shading_colors()), then of the 3D (JO_VDP1_CLIP_GOURAUD_TABLE_OFFSET)
/** @brief Bytes of a VDP1 command */
# define JO_VDP1_COMMAND_SIZE               (32)
/** @brief Smallest size of each of the 2 command tables of the VDP1 VRAM: 32 KB, enough for 1000 commands per frame */
# define JO_VDP1_COMMAND_TABLE_MIN_SIZE     (0x8000)
/** @brief Places of a command table kept for what the engine adds to a frame (the jump, the end command...) */
# define JO_VDP1_COMMAND_TABLE_MARGIN       (24)
/** @brief A command table is a multiple of 8 KB */
# define JO_VDP1_COMMAND_TABLE_ROUNDING     (0x2000)
/** @brief Size of each of the 2 command tables of the VDP1 VRAM (the table A then the table B, from the start of the VRAM):
 *  32 KB up to JO_VDP1_MAX_COMMANDS = 1000 (the default), more for more commands per frame (64 KB each for 2000) */
# define JO_VDP1_COMMAND_TABLE_SIZE         \
    (((JO_VDP1_MAX_COMMANDS + JO_VDP1_COMMAND_TABLE_MARGIN) * JO_VDP1_COMMAND_SIZE + JO_VDP1_COMMAND_TABLE_ROUNDING - 1) / \
     JO_VDP1_COMMAND_TABLE_ROUNDING * JO_VDP1_COMMAND_TABLE_ROUNDING <= JO_VDP1_COMMAND_TABLE_MIN_SIZE ? JO_VDP1_COMMAND_TABLE_MIN_SIZE : \
     ((JO_VDP1_MAX_COMMANDS + JO_VDP1_COMMAND_TABLE_MARGIN) * JO_VDP1_COMMAND_SIZE + JO_VDP1_COMMAND_TABLE_ROUNDING - 1) / \
     JO_VDP1_COMMAND_TABLE_ROUNDING * JO_VDP1_COMMAND_TABLE_ROUNDING)
/** @brief VDP1 Sprite base address: after the 2 command tables (0x10000 up to 1000 commands per frame; the memory of the
 *  textures shrinks by what bigger tables take) */
# ifdef JO_PC
#  define JO_VDP1_TEXTURE_DEF_BASE_ADDRESS  (JO_VDP1_COMMAND_TABLE_MIN_SIZE * 2)
# else
#  define JO_VDP1_TEXTURE_DEF_BASE_ADDRESS  (JO_VDP1_COMMAND_TABLE_SIZE * 2)
# endif

/*
██╗   ██╗██████╗ ██████╗ ██████╗
██║   ██║██╔══██╗██╔══██╗╚════██╗
██║   ██║██║  ██║██████╔╝ █████╔╝
╚██╗ ██╔╝██║  ██║██╔═══╝ ██╔═══╝
 ╚████╔╝ ██████╔╝██║     ███████╗
  ╚═══╝  ╚═════╝ ╚═╝     ╚══════╝

*/
/** @brief VDP2 I/O register address */
# define JO_VDP2_REG                (0x25F80000)
/** @brief Last VDP2 I/O register address */
# define JO_VDP2_LAST_REG           (0x25F8011E)
/** @brief VDP2 VRAM (512 kilobytes) = A0 + A1 + B0 + B1 */
# define JO_VDP2_VRAM               (0x25E00000)
/** @brief VDP2 VRAM Bank A0 (128 kilobytes) */
# define JO_VDP2_VRAM_A0            (JO_VDP2_VRAM)
/** @brief VDP2 VRAM Bank A1 (128 kilobytes) */
# define JO_VDP2_VRAM_A1            (0x25E20000)
/** @brief VDP2 VRAM Bank B0 (128 kilobytes) */
# define JO_VDP2_VRAM_B0            (0x25E40000)
/** @brief VDP2 VRAM Bank B1 (128 kilobytes) */
# define JO_VDP2_VRAM_B1            (0x25E60000)
/** @brief VDP2 Color RAM (4 kilobytes) */
# define JO_VDP2_CRAM               (0x25F00000)
/** @brief Define the maximum of palette (the 256 colors palettes of the color RAM)
 *  @warning MC Hammer: don't touch this
 */
# define JO_PALETTE_MAX             (8)
/** @brief Colors of a sub-palette: a palette is JO_PALETTE_SUBPALETTES sub-palettes of 16 colors, for the 16 colors
 *  sprites in color bank mode (jo_sprite_add_4bits_image(), jo_sprite_set_palette_4bits(), jo_palette_set_subpalette())
 */
# define JO_PALETTE_SUBPALETTE_COLORS (16)
/** @brief Sub-palettes of a palette */
# define JO_PALETTE_SUBPALETTES     (16)
/** @brief VDP2 VRAM Bank size (128 kilobytes) */
# define JO_VDP2_BANK_SIZE          (0x20000)

/** @brief VDP2 VRAM of the cells (character patterns) of NBG0 (bank A1) */
# define JO_VDP2_NBG0_CEL_ADR       (JO_VDP2_VRAM_A1)
/** @brief VDP2 VRAM of the map (pattern names) of NBG0 (bank B1) */
# define JO_VDP2_NBG0_MAP_ADR       (JO_VDP2_VRAM_B1)
/** @brief VDP2 VRAM of the cells (character patterns) of NBG1 (bank A0) */
# define JO_VDP2_NBG1_CEL_ADR       (JO_VDP2_VRAM_A0)
/** @brief VDP2 VRAM of the map (pattern names) of NBG1 (bank B0) */
# define JO_VDP2_NBG1_MAP_ADR       (JO_VDP2_VRAM_B0)


/** @brief TVMD: TV screen mode (display on, border color, interlace, resolution) */
# define JO_VDP2_TVMD        (*(volatile unsigned short *)0x25F80000) // 0x8110 0x8120
/* 180002 - r/w - EXTEN - External Signal Enable Register
 bit-> /----15----|----14----|----13----|----12----|----11----|----10----|----09----|----08----\
       |    --    |    --    |    --    |    --    |    --    |    --    | EXLTEN   | EXSYEN   |
       |----07----|----06----|----05----|----04----|----03----|----02----|----01----|----00----|
       |    --    |    --    |    --    |    --    |    --    |    --    | DASEL    | EXBGEN   |
       \----------|----------|----------|----------|----------|----------|----------|---------*/
/** @brief EXTEN: external signal enable */
# define JO_VDP2_EXTEN       (*(volatile unsigned short *)0x25F80002) // 0x0
/** @brief TVSTAT: screen status (read only: PAL, odd field, blanking, latch of the external signal) */
# define JO_VDP2_TVSTAT      (*(volatile unsigned short *)0x25F80004) // N/A
/** @brief TVSTAT: PAL console (50 Hz) */
# define JO_VDP2_TVSTAT_PAL  (1 << 0)
/** @brief TVSTAT: odd field of an interlace mode */
# define JO_VDP2_TVSTAT_ODD  (1 << 1)
/** @brief TVSTAT: HCNT and VCNT were latched by the external signal (a light gun) since the last read of TVSTAT (the read
 *  clears it) */
# define JO_VDP2_TVSTAT_EXLTFG  (1 << 9)
/** @brief EXTEN: HCNT and VCNT are latched by the external signal (the light sensor of a light gun, see the EXLE register of
 *  the SMPC) instead of the reads of EXTEN */
# define JO_VDP2_EXTEN_EXLTEN   (1 << 9)

/* 180006 - r/w - VRSIZE - VRAM Size
 bit-> /----15----|----14----|----13----|----12----|----11----|----10----|----09----|----08----\
       | VRAMSZ   |    --    |    --    |    --    |    --    |    --    |    --    |    --    |
       |----07----|----06----|----05----|----04----|----03----|----02----|----01----|----00----|
       |    --    |    --    |    --    |    --    | VER3     | VER2     | VER1     | VER0     |
       \----------|----------|----------|----------|----------|----------|----------|---------*/
/** @brief VRSIZE: VRAM size and version of the VDP2 */
# define JO_VDP2_VRSIZE      (*(volatile unsigned short *)0x25F80006) // 0x0

/* 180008 - r/o - HCNT - H-Counter
  bit-> /----15----|----14----|----13----|----12----|----11----|----10----|----09----|----08----\
        |    --    |    --    |    --    |    --    |    --    |    --    | HCT9     | HCT8     |
        |----07----|----06----|----05----|----04----|----03----|----02----|----01----|----00----|
        | HCT7     | HCT6     | HCT5     | HCT4     | HCT3     | HCT2     | HCT1     | HCT0     |
        \----------|----------|----------|----------|----------|----------|----------|---------*/
/** @brief HCNT: horizontal counter (read only, latched by EXTEN or by the external signal) */
# define JO_VDP2_HCNT        (*(volatile unsigned short *)0x25F80008) // 0x275 0x26B

/* 18000A - r/o - VCNT - V-Counter
  bit-> /----15----|----14----|----13----|----12----|----11----|----10----|----09----|----08----\
        |    --    |    --    |    --    |    --    |    --    |    --    | VCT9     | VCT8     |
        |----07----|----06----|----05----|----04----|----03----|----02----|----01----|----00----|
        | VCT7     | VCT6     | VCT5     | VCT4     | VCT3     | VCT2     | VCT1     | VCT0     |
        \----------|----------|----------|----------|----------|----------|----------|---------*/
/** @brief VCNT: vertical counter (read only, latched by EXTEN or by the external signal) */
# define JO_VDP2_VCNT        (*(volatile unsigned short *)0x25F8000A) // 0x36

/* 18000E - r/w - RAMCTL - RAM Control
 bit-> /----15----|----14----|----13----|----12----|----11----|----10----|----09----|----08----\
       |  CRKTE   |    --    | CRMD1    | CRMD0    |    --    |    --    | VRBMD    | VRAMD    |
       |----07----|----06----|----05----|----04----|----03----|----02----|----01----|----00----|
       | RDBSB11  | RDBSB10  | RDBSB01  | RDBSB00  | RDBSA11  | RDBSA10  | RDBSA01  | RDBSA00  |
       \----------|----------|----------|----------|----------|----------|----------|---------*/
/** @brief RAMCTL: RAM control (color RAM mode, VRAM banks split, coefficient table in the color RAM) */
# define JO_VDP2_RAMCTL      (*(volatile unsigned short *)0x25F8000E) // 0x1327

/** @brief CYCA0L: VRAM cycle pattern of the bank A0, timings T0 to T3 */
# define JO_VDP2_CYCA0L      (*(volatile unsigned short *)0x25F80010) // 0x5555
/** @brief CYCA0U: VRAM cycle pattern of the bank A0, timings T4 to T7 */
# define JO_VDP2_CYCA0U      (*(volatile unsigned short *)0x25F80012) // 0xFEEE
/** @brief CYCA1L: VRAM cycle pattern of the bank A1, timings T0 to T3 */
# define JO_VDP2_CYCA1L      (*(volatile unsigned short *)0x25F80014) // 0x5555
/** @brief CYCA1U: VRAM cycle pattern of the bank A1, timings T4 to T7 */
# define JO_VDP2_CYCA1U      (*(volatile unsigned short *)0x25F80016) // 0xFEEE
/** @brief CYCB0L: VRAM cycle pattern of the bank B0, timings T0 to T3 */
# define JO_VDP2_CYCB0L      (*(volatile unsigned short *)0x25F80018) // 0xFFFF
/** @brief CYCB0U: VRAM cycle pattern of the bank B0, timings T4 to T7 */
# define JO_VDP2_CYCB0U      (*(volatile unsigned short *)0x25F8001A) // 0xEEEE
/** @brief CYCB1L: VRAM cycle pattern of the bank B1, timings T0 to T3 */
# define JO_VDP2_CYCB1L      (*(volatile unsigned short *)0x25F8001C) // 0x44F
/** @brief CYCB1U: VRAM cycle pattern of the bank B1, timings T4 to T7 */
# define JO_VDP2_CYCB1U      (*(volatile unsigned short *)0x25F8001E) // 0xEEEE

/* 180020 - r/w - BGON - SCREEN DISPLAY ENABLE

  this register allows each tilemap to be enabled or disabled and also which layers are solid

  bit-> /----15----|----14----|----13----|----12----|----11----|----10----|----09----|----08----\
        |    --    |    --    |    --    | R0TPON   | N3TPON   | N2TPON   | N1TPON   | N0TPON   |
        |----07----|----06----|----05----|----04----|----03----|----02----|----01----|----00----|
        |    --    |    --    | R1ON     | R0ON     | N3ON     | N2ON     | N1ON     | N0ON     |
        \----------|----------|----------|----------|----------|----------|----------|---------*/
/** @brief BGON: screen display enable (each screen on, transparency of the color 0 off) */
# define JO_VDP2_BGON        (*(volatile unsigned short *)0x25F80020) // 0x3

/*
180022 - MZCTL - Mosaic Control
bit->  /----15----|----14----|----13----|----12----|----11----|----10----|----09----|----08----\
       |    --    |    --    |    --    |    --    |    --    |    --    |    --    |    --    |
       |----07----|----06----|----05----|----04----|----03----|----02----|----01----|----00----|
       |    --    |    --    |    --    |    --    |    --    |    --    |    --    |    --    |
       \----------|----------|----------|----------|----------|----------|----------|---------*/
/** @brief MZCTL: mosaic control (screens with a mosaic, mosaic size) */
# define JO_VDP2_MZCTL       (*(volatile unsigned short *)0x25F80022) // 0x0
/** @brief SFSEL: special function code select (code A or B for each screen) */
# define JO_VDP2_SFSEL       (*(volatile unsigned short *)0x25F80024) // 0x0
/** @brief SFCODE: special function codes A and B */
# define JO_VDP2_SFCODE      (*(volatile unsigned short *)0x25F80026) // 0x0
/** @brief CHCTLA: character control of NBG0 and NBG1 (colors, bitmap or cells, bitmap size, character size) */
# define JO_VDP2_CHCTLA      (*(volatile unsigned short *)0x25F80028) // 0x3210
/** @brief CHCTLB: character control of NBG2, NBG3 and RBG0 */
# define JO_VDP2_CHCTLB      (*(volatile unsigned short *)0x25F8002A) // 0x1000
/*
18002C - BMPNA - Bitmap Palette Number (NBG0, NBG1)
 bit-> /----15----|----14----|----13----|----12----|----11----|----10----|----09----|----08----\
       |    --    |    --    |    --    |    --    |    --    |    --    |    --    |    --    |
       |----07----|----06----|----05----|----04----|----03----|----02----|----01----|----00----|
       |    --    |    --    |    --    |    --    |    --    |    --    |    --    |    --    |
       \----------|----------|----------|----------|----------|----------|----------|---------*/
/** @brief BMPNA: bitmap palette number of NBG0 and NBG1 */
# define JO_VDP2_BMPNA       (*(volatile unsigned short *)0x25F8002C) // 0x0

/* 18002E - Bitmap Palette Number (RBG0)
 bit-> /----15----|----14----|----13----|----12----|----11----|----10----|----09----|----08----\
       |    --    |    --    |    --    |    --    |    --    |    --    |    --    |    --    |
       |----07----|----06----|----05----|----04----|----03----|----02----|----01----|----00----|
       |    --    |    --    |    --    |    --    |    --    |    --    |    --    |    --    |
       \----------|----------|----------|----------|----------|----------|----------|---------*/
/** @brief BMPNB: bitmap palette number of RBG0 */
# define JO_VDP2_BMPNB       (*(volatile unsigned short *)0x25F8002E) // 0x0

/* 180030 - PNCN0 - Pattern Name Control (NBG0)
 bit-> /----15----|----14----|----13----|----12----|----11----|----10----|----09----|----08----\
       | N0PNB    | N0CNSM   |    --    |    --    |    --    |    --    | N0SPR    | N0SCC    |
       |----07----|----06----|----05----|----04----|----03----|----02----|----01----|----00----|
       | N0SPLT6  | N0SPLT5  | N0SPLT4  | N0SPCN4  | N0SPCN3  | N0SPCN2  | N0SPCN1  | N0SPCN0  |
       \----------|----------|----------|----------|----------|----------|----------|---------*/
/** @brief PNCN0: pattern name control of NBG0 (1 or 2 words per pattern name, supplementary bits) */
# define JO_VDP2_PNCN0       (*(volatile unsigned short *)0x25F80030) // 0x800C
/** @brief PNCN1: pattern name control of NBG1 (1 or 2 words per pattern name, supplementary bits) */
# define JO_VDP2_PNCN1       (*(volatile unsigned short *)0x25F80032) // 0xC00E
/** @brief PNCN2: pattern name control of NBG2 (1 or 2 words per pattern name, supplementary bits) */
# define JO_VDP2_PNCN2       (*(volatile unsigned short *)0x25F80034) // 0xC000
/** @brief PNCN3: pattern name control of NBG3 (1 or 2 words per pattern name, supplementary bits) */
# define JO_VDP2_PNCN3       (*(volatile unsigned short *)0x25F80036) // 0xC000
/** @brief PNCR: pattern name control of RBG0 */
# define JO_VDP2_PNCR        (*(volatile unsigned short *)0x25F80038) // 0xC000
/** @brief PLSZ: plane size of each screen and of the rotation parameters (1x1, 2x1 or 2x2 pages) */
# define JO_VDP2_PLSZ        (*(volatile unsigned short *)0x25F8003A) // 0x0
/** @brief MPOFN: map offset of NBG0 to NBG3 (high bits of the plane numbers) */
# define JO_VDP2_MPOFN       (*(volatile unsigned short *)0x25F8003C) // 0x0
/** @brief MPOFR: map offset of the rotation parameters A and B */
# define JO_VDP2_MPOFR       (*(volatile unsigned short *)0x25F8003E) // 0x0

/** @brief MPABN0: map of NBG0, planes A and B */
# define JO_VDP2_MPABN0      (*(volatile unsigned short *)0x25F80040) // 0x3B3B
/** @brief MPCDN0: map of NBG0, planes C and D */
# define JO_VDP2_MPCDN0      (*(volatile unsigned short *)0x25F80042) // 0x3B3B
/** @brief MPABN1: map of NBG1, planes A and B */
# define JO_VDP2_MPABN1      (*(volatile unsigned short *)0x25F80044) // 0x3939
/** @brief MPCDN1: map of NBG1, planes C and D */
# define JO_VDP2_MPCDN1      (*(volatile unsigned short *)0x25F80046) // 0x3939
/** @brief MPABN2: map of NBG2, planes A and B */
# define JO_VDP2_MPABN2      (*(volatile unsigned short *)0x25F80048) // 0x0
/** @brief MPCDN2: map of NBG2, planes C and D */
# define JO_VDP2_MPCDN2      (*(volatile unsigned short *)0x25F8004A) // 0x0
/** @brief MPABN3: map of NBG3, planes A and B */
# define JO_VDP2_MPABN3      (*(volatile unsigned short *)0x25F8004C) // 0x0
/** @brief MPCDN3: map of NBG3, planes C and D */
# define JO_VDP2_MPCDN3      (*(volatile unsigned short *)0x25F8004E) // 0x0

/** @brief MPABRA: map of the rotation parameter A, planes A and B */
# define JO_VDP2_MPABRA      (*(volatile unsigned short *)0x25F80050) // 0x2020
/** @brief MPCDRA: map of the rotation parameter A, planes C and D */
# define JO_VDP2_MPCDRA      (*(volatile unsigned short *)0x25F80052) // 0x2020
/** @brief MPEFRA: map of the rotation parameter A, planes E and F */
# define JO_VDP2_MPEFRA      (*(volatile unsigned short *)0x25F80054) // 0x2020
/** @brief MPGHRA: map of the rotation parameter A, planes G and H */
# define JO_VDP2_MPGHRA      (*(volatile unsigned short *)0x25F80056) // 0x2020
/** @brief MPIJRA: map of the rotation parameter A, planes I and J */
# define JO_VDP2_MPIJRA      (*(volatile unsigned short *)0x25F80058) // 0x2020
/** @brief MPKLRA: map of the rotation parameter A, planes K and L */
# define JO_VDP2_MPKLRA      (*(volatile unsigned short *)0x25F8005A) // 0x2020
/** @brief MPMNRA: map of the rotation parameter A, planes M and N */
# define JO_VDP2_MPMNRA      (*(volatile unsigned short *)0x25F8005C) // 0x2020
/** @brief MPOPRA: map of the rotation parameter A, planes O and P */
# define JO_VDP2_MPOPRA      (*(volatile unsigned short *)0x25F8005E) // 0x2020

/** @brief MPABRB: map of the rotation parameter B, planes A and B */
# define JO_VDP2_MPABRB      (*(volatile unsigned short *)0x25F80060) // 0x2828
/** @brief MPCDRB: map of the rotation parameter B, planes C and D */
# define JO_VDP2_MPCDRB      (*(volatile unsigned short *)0x25F80062) // 0x2828
/** @brief MPEFRB: map of the rotation parameter B, planes E and F */
# define JO_VDP2_MPEFRB      (*(volatile unsigned short *)0x25F80064) // 0x2828
/** @brief MPGHRB: map of the rotation parameter B, planes G and H */
# define JO_VDP2_MPGHRB      (*(volatile unsigned short *)0x25F80066) // 0x2838
/** @brief MPIJRB: map of the rotation parameter B, planes I and J */
# define JO_VDP2_MPIJRB      (*(volatile unsigned short *)0x25F80068) // 0x2828
/** @brief MPKLRB: map of the rotation parameter B, planes K and L */
# define JO_VDP2_MPKLRB      (*(volatile unsigned short *)0x25F8006A) // 0x2828
/** @brief MPMNRB: map of the rotation parameter B, planes M and N */
# define JO_VDP2_MPMNRB      (*(volatile unsigned short *)0x25F8006C) // 0x2828
/** @brief MPOPRB: map of the rotation parameter B, planes O and P */
# define JO_VDP2_MPOPRB      (*(volatile unsigned short *)0x25F8006E) // 0x2828

/** @brief SCXIN0: horizontal scroll of NBG0, integer part */
# define JO_VDP2_SCXIN0      (*(volatile unsigned short *)0x25F80070) // 0x0
/** @brief SCXDN0: horizontal scroll of NBG0, fractional part */
# define JO_VDP2_SCXDN0      (*(volatile unsigned short *)0x25F80072) // 0x0
/** @brief SCYIN0: vertical scroll of NBG0, integer part */
# define JO_VDP2_SCYIN0      (*(volatile unsigned short *)0x25F80074) // 0x0
/** @brief SCYDN0: vertical scroll of NBG0, fractional part */
# define JO_VDP2_SCYDN0      (*(volatile unsigned short *)0x25F80076) // 0x0
/** @brief ZMXIN0: horizontal coordinate increment (zoom) of NBG0, integer part */
# define JO_VDP2_ZMXIN0      (*(volatile unsigned short *)0x25F80078) // 0x1
/** @brief ZMXDN0: horizontal coordinate increment (zoom) of NBG0, fractional part */
# define JO_VDP2_ZMXDN0      (*(volatile unsigned short *)0x25F8007A) // 0x0
/** @brief ZMYIN0: vertical coordinate increment (zoom) of NBG0, integer part */
# define JO_VDP2_ZMYIN0      (*(volatile unsigned short *)0x25F8007C) // 0x1
/** @brief ZMYDN0: vertical coordinate increment (zoom) of NBG0, fractional part */
# define JO_VDP2_ZMYDN0      (*(volatile unsigned short *)0x25F8007E) // 0x0

/** @brief SCXIN1: horizontal scroll of NBG1, integer part */
# define JO_VDP2_SCXIN1      (*(volatile unsigned short *)0x25F80080) // 0x0
/** @brief SCXDN1: horizontal scroll of NBG1, fractional part */
# define JO_VDP2_SCXDN1      (*(volatile unsigned short *)0x25F80082) // 0x0
/** @brief SCYIN1: vertical scroll of NBG1, integer part */
# define JO_VDP2_SCYIN1      (*(volatile unsigned short *)0x25F80084) // 0x0
/** @brief SCYDN1: vertical scroll of NBG1, fractional part */
# define JO_VDP2_SCYDN1      (*(volatile unsigned short *)0x25F80086) // 0x0
/** @brief ZMXIN1: horizontal coordinate increment (zoom) of NBG1, integer part */
# define JO_VDP2_ZMXIN1      (*(volatile unsigned short *)0x25F80088) // 0x1
/** @brief ZMXDN1: horizontal coordinate increment (zoom) of NBG1, fractional part */
# define JO_VDP2_ZMXDN1      (*(volatile unsigned short *)0x25F8008A) // 0x0
/** @brief ZMYIN1: vertical coordinate increment (zoom) of NBG1, integer part */
# define JO_VDP2_ZMYIN1      (*(volatile unsigned short *)0x25F8008C) // 0x1
/** @brief ZMYDN1: vertical coordinate increment (zoom) of NBG1, fractional part */
# define JO_VDP2_ZMYDN1      (*(volatile unsigned short *)0x25F8008E) // 0x0

/** @brief SCXN2: horizontal scroll of NBG2 (integer) */
# define JO_VDP2_SCXN2       (*(volatile unsigned short *)0x25F80090) // 0x0
/** @brief SCYN2: vertical scroll of NBG2 (integer) */
# define JO_VDP2_SCYN2       (*(volatile unsigned short *)0x25F80092) // 0x0
/** @brief SCXN3: horizontal scroll of NBG3 (integer) */
# define JO_VDP2_SCXN3       (*(volatile unsigned short *)0x25F80094) // 0x0
/** @brief SCYN3: vertical scroll of NBG3 (integer) */
# define JO_VDP2_SCYN3       (*(volatile unsigned short *)0x25F80096) // 0x0
/** @brief ZMCTL: reduction enable of NBG0 and NBG1 (zoom out to 1/2 or 1/4) */
# define JO_VDP2_ZMCTL       (*(volatile unsigned short *)0x25F80098) // 0x0
/** @brief SCRCTL: line scroll and vertical cell scroll control of NBG0 and NBG1 */
# define JO_VDP2_SCRCTL      (*(volatile unsigned short *)0x25F8009A) // 0x0
/** @brief VCSTAU: vertical cell scroll table address, high word */
# define JO_VDP2_VCSTAU      (*(volatile unsigned short *)0x25F8009C) // 0x0
/** @brief VCSTAL: vertical cell scroll table address, low word */
# define JO_VDP2_VCSTAL      (*(volatile unsigned short *)0x25F8009E) // 0x0

/** @brief LSTA0U: line scroll table address of NBG0, high word */
# define JO_VDP2_LSTA0U      (*(volatile unsigned short *)0x25F800A0) // 0x0
/** @brief LSTA0L: line scroll table address of NBG0, low word */
# define JO_VDP2_LSTA0L      (*(volatile unsigned short *)0x25F800A2) // 0x0
/** @brief LSTA1U: line scroll table address of NBG1, high word */
# define JO_VDP2_LSTA1U      (*(volatile unsigned short *)0x25F800A4) // 0x0
/** @brief LSTA1L: line scroll table address of NBG1, low word */
# define JO_VDP2_LSTA1L      (*(volatile unsigned short *)0x25F800A6) // 0x0
/** @brief LCTAU: line color screen table address, high word (with the per line mode bit) */
# define JO_VDP2_LCTAU       (*(volatile unsigned short *)0x25F800A8) // 0x0
/** @brief LCTAL: line color screen table address, low word */
# define JO_VDP2_LCTAL       (*(volatile unsigned short *)0x25F800AA) // 0x0
/** @brief BKTAU: back screen table address, high word (with the per line mode bit) */
# define JO_VDP2_BKTAU       (*(volatile unsigned short *)0x25F800AC) // 0x12F1
/** @brief BKTAL: back screen table address, low word */
# define JO_VDP2_BKTAL       (*(volatile unsigned short *)0x25F800AE) // 0xFFFF

/** @brief RPMD: rotation parameter mode (parameter A, B, switched by the coefficients or by a window) */
# define JO_VDP2_RPMD        (*(volatile unsigned short *)0x25F800B0) // 0x0
/** @brief RPRCTL: rotation parameter read control (values read again at each line) */
# define JO_VDP2_RPRCTL      (*(volatile unsigned short *)0x25F800B2) // 0x0
/** @brief KTCTL: coefficient table control of the rotation parameters A and B */
# define JO_VDP2_KTCTL       (*(volatile unsigned short *)0x25F800B4) // 0x0
/** @brief KTAOF: coefficient table address offset of the rotation parameters A and B */
# define JO_VDP2_KTAOF       (*(volatile unsigned short *)0x25F800B6) // 0x0
/** @brief OVPNRA: screen over pattern name of the rotation parameter A */
# define JO_VDP2_OVPNRA      (*(volatile unsigned short *)0x25F800B8) // 0x0
/** @brief OVPNRB: screen over pattern name of the rotation parameter B */
# define JO_VDP2_OVPNRB      (*(volatile unsigned short *)0x25F800BA) // 0x0
/** @brief RPTAU: rotation parameter table address, high word */
# define JO_VDP2_RPTAU       (*(volatile unsigned short *)0x25F800BC) // 0x1
/** @brief RPTAL: rotation parameter table address, low word */
# define JO_VDP2_RPTAL       (*(volatile unsigned short *)0x25F800BE) // 0xFF80

/** @brief WPSX0: window 0, horizontal start */
# define JO_VDP2_WPSX0       (*(volatile unsigned short *)0x25F800C0) // 0x0
/** @brief WPSY0: window 0, vertical start */
# define JO_VDP2_WPSY0       (*(volatile unsigned short *)0x25F800C2) // 0x0
/** @brief WPEX0: window 0, horizontal end */
# define JO_VDP2_WPEX0       (*(volatile unsigned short *)0x25F800C4) // 0x27E  SCRW-1
/** @brief WPEY0: window 0, vertical end */
# define JO_VDP2_WPEY0       (*(volatile unsigned short *)0x25F800C6) // 0x1BE  SCRH-1
/** @brief WPSX1: window 1, horizontal start */
# define JO_VDP2_WPSX1       (*(volatile unsigned short *)0x25F800C8) // 0x0
/** @brief WPSY1: window 1, vertical start */
# define JO_VDP2_WPSY1       (*(volatile unsigned short *)0x25F800CA) // 0x0
/** @brief WPEX1: window 1, horizontal end */
# define JO_VDP2_WPEX1       (*(volatile unsigned short *)0x25F800CC) // 0x27E  SCRW-1
/** @brief WPEY1: window 1, vertical end */
# define JO_VDP2_WPEY1       (*(volatile unsigned short *)0x25F800CE) // 0x1BE  SCRH-1

/** @brief WCTLA: window control of NBG0 and NBG1 */
# define JO_VDP2_WCTLA       (*(volatile unsigned short *)0x25F800D0) // 0x0
/** @brief WCTLB: window control of NBG2 and NBG3 */
# define JO_VDP2_WCTLB       (*(volatile unsigned short *)0x25F800D2) // 0x0
/** @brief WCTLC: window control of RBG0 and of the sprites */
# define JO_VDP2_WCTLC       (*(volatile unsigned short *)0x25F800D4) // 0x0
/** @brief WCTLD: window control of the rotation parameters and of the color calculation */
# define JO_VDP2_WCTLD       (*(volatile unsigned short *)0x25F800D6) // 0x0
/** @brief LWTA0U: line window table address of the window 0, high word (with the enable bit) */
# define JO_VDP2_LWTA0U      (*(volatile unsigned short *)0x25F800D8) // 0x0
/** @brief LWTA0L: line window table address of the window 0, low word */
# define JO_VDP2_LWTA0L      (*(volatile unsigned short *)0x25F800DA) // 0x0
/** @brief LWTA1U: line window table address of the window 1, high word (with the enable bit) */
# define JO_VDP2_LWTA1U      (*(volatile unsigned short *)0x25F800DC) // 0x0
/** @brief LWTA1L: line window table address of the window 1, low word */
# define JO_VDP2_LWTA1L      (*(volatile unsigned short *)0x25F800DE) // 0x0

/** @brief SPCTL: sprite control (sprite type, sprite window, color mode of the frame buffer) */
# define JO_VDP2_SPCTL       (*(volatile unsigned short *)0x25F800E0) // 0x23
/** @brief SDCTL: shadow control (screens darkened by the shadow sprites) */
# define JO_VDP2_SDCTL       (*(volatile unsigned short *)0x25F800E2) // 0x0
/** @brief CRAOFA: color RAM address offset of NBG0 to NBG3 */
# define JO_VDP2_CRAOFA      (*(volatile unsigned short *)0x25F800E4) // 0x0
/** @brief CRAOFB: color RAM address offset of RBG0 and of the sprites */
# define JO_VDP2_CRAOFB      (*(volatile unsigned short *)0x25F800E6) // 0x0
/** @brief CRAOFB: sprite color RAM address offset bits */
# define JO_VDP2_CRAOFB_SPRITE_OFFSET_MASK  (0x00F0)
/** @brief CRAOFB: sprite color RAM address offset value (0 to 7) */
# define JO_VDP2_CRAOFB_SPRITE_OFFSET(N)    (((N) & 7) << 4)
/** @brief LNCLEN: line color screen enable (screens mixed with the line color screen) */
# define JO_VDP2_LNCLEN      (*(volatile unsigned short *)0x25F800E8) // 0x0
/** @brief SFPRMD: special priority mode of each screen */
# define JO_VDP2_SFPRMD      (*(volatile unsigned short *)0x25F800EA) // 0x0
/** @brief CCCTL: color calculation control (screens mixed, ratio or add mode, extended mode) */
# define JO_VDP2_CCCTL       (*(volatile unsigned short *)0x25F800EC) // 0x0
/** @brief SFCCMD: special color calculation mode of each screen */
# define JO_VDP2_SFCCMD      (*(volatile unsigned short *)0x25F800EE) // 0x0

/** @brief PRISA: priority numbers of the sprite registers 0 and 1 */
# define JO_VDP2_PRISA       (*(volatile unsigned short *)0x25F800F0) // 0x506
/** @brief PRISB: priority numbers of the sprite registers 2 and 3 */
# define JO_VDP2_PRISB       (*(volatile unsigned short *)0x25F800F2) // 0x505
/** @brief PRISC: priority numbers of the sprite registers 4 and 5 */
# define JO_VDP2_PRISC       (*(volatile unsigned short *)0x25F800F4) // 0x505
/** @brief PRISD: priority numbers of the sprite registers 6 and 7 */
# define JO_VDP2_PRISD       (*(volatile unsigned short *)0x25F800F6) // 0x505
/** @brief PRINA: priority numbers of NBG0 and NBG1 */
# define JO_VDP2_PRINA       (*(volatile unsigned short *)0x25F800F8) // 0x607
/** @brief PRINB: priority numbers of NBG2 and NBG3 */
# define JO_VDP2_PRINB       (*(volatile unsigned short *)0x25F800FA) // 0x102
/** @brief PRIR: priority number of RBG0 */
# define JO_VDP2_PRIR        (*(volatile unsigned short *)0x25F800FC) // 0x4
/** @brief Reserved register (between PRIR and CCRSA) */
# define JO_VDP2_RESERVE     (*(volatile unsigned short *)0x25F800FE) // 0x0

/** @brief CCRSA: color calculation ratios of the sprite registers 0 and 1 */
# define JO_VDP2_CCRSA       (*(volatile unsigned short *)0x25F80100) // 0x0
/** @brief CCRSB: color calculation ratios of the sprite registers 2 and 3 */
# define JO_VDP2_CCRSB       (*(volatile unsigned short *)0x25F80102) // 0x0
/** @brief CCRSC: color calculation ratios of the sprite registers 4 and 5 */
# define JO_VDP2_CCRSC       (*(volatile unsigned short *)0x25F80104) // 0x0
/** @brief CCRSD: color calculation ratios of the sprite registers 6 and 7 */
# define JO_VDP2_CCRSD       (*(volatile unsigned short *)0x25F80106) // 0x0
/** @brief CCRNA: color calculation ratios of NBG0 and NBG1 */
# define JO_VDP2_CCRNA       (*(volatile unsigned short *)0x25F80108) // 0x0
/** @brief CCRNB: color calculation ratios of NBG2 and NBG3 */
# define JO_VDP2_CCRNB       (*(volatile unsigned short *)0x25F8010A) // 0x0
/** @brief CCRR: color calculation ratio of RBG0 */
# define JO_VDP2_CCRR        (*(volatile unsigned short *)0x25F8010C) // 0x0
/** @brief CCRLB: color calculation ratios of the line color screen and of the back screen */
# define JO_VDP2_CCRLB       (*(volatile unsigned short *)0x25F8010E) // 0x0

/** @brief CLOFEN: color offset enable of each screen */
# define JO_VDP2_CLOFEN      (*(volatile unsigned short *)0x25F80110) // 0x0
/** @brief CLOFSL: color offset select of each screen (offset A or B) */
# define JO_VDP2_CLOFSL      (*(volatile unsigned short *)0x25F80112) // 0x0
/** @brief COAR: color offset A, red (signed, 9 bits) */
# define JO_VDP2_COAR        (*(volatile unsigned short *)0x25F80114) // 0x0
/** @brief COAG: color offset A, green (signed, 9 bits) */
# define JO_VDP2_COAG        (*(volatile unsigned short *)0x25F80116) // 0x0
/** @brief COAB: color offset A, blue (signed, 9 bits) */
# define JO_VDP2_COAB        (*(volatile unsigned short *)0x25F80118) // 0x0
/** @brief COBR: color offset B, red (signed, 9 bits) */
# define JO_VDP2_COBR        (*(volatile unsigned short *)0x25F8011A) // 0x0
/** @brief COBG: color offset B, green (signed, 9 bits) */
# define JO_VDP2_COBG        (*(volatile unsigned short *)0x25F8011C) // 0x0
/** @brief COBB: color offset B, blue (signed, 9 bits) */
# define JO_VDP2_COBB        (*(volatile unsigned short *)0x25F8011E) // 0x0

/*
██╗    ██╗ ██████╗ ██████╗ ██╗  ██╗    ██████╗  █████╗ ███╗   ███╗
██║    ██║██╔═══██╗██╔══██╗██║ ██╔╝    ██╔══██╗██╔══██╗████╗ ████║
██║ █╗ ██║██║   ██║██████╔╝█████╔╝     ██████╔╝███████║██╔████╔██║
██║███╗██║██║   ██║██╔══██╗██╔═██╗     ██╔══██╗██╔══██║██║╚██╔╝██║
╚███╔███╔╝╚██████╔╝██║  ██║██║  ██╗    ██║  ██║██║  ██║██║ ╚═╝ ██║
 ╚══╝╚══╝  ╚═════╝ ╚═╝  ╚═╝╚═╝  ╚═╝    ╚═╝  ╚═╝╚═╝  ╚═╝╚═╝     ╚═╝

*/

/** @brief High work RAM (1 MB): the fastest memory of the CPUs */
# define JO_WORK_RAM_HIGH                       (0x06000000)
#ifdef JO_PC
// (Windows puts its own memory around 0x00200000)
# define JO_WORK_RAM_LOW                        (0x08200000)
#else
/** @brief Low work RAM (1 MB): read much slower by the CPUs, no SCU DMA */
# define JO_WORK_RAM_LOW                        (0x00200000)
#endif
/** @brief Size of the high or low work RAM */
# define JO_WORK_RAM_SIZE                       (0x100000)
/** @brief ROM BIOS functions */
# define JO_WORK_RAM_BOOT_ROM                   (0x06000000)
/** @brief Slave CPU stack */
# define JO_WORK_RAM_SLAVE_CPU_STACK_AREA       (0x06000800)
/** @brief Master CPU stack (used by the boot ROM) */
# define JO_WORK_RAM_MASTER_CPU_DEFAULT_STACK   (0x06001000)
/** @brief IP.BIN and boot ROM work area */
# define JO_WORK_RAM_UNKNOWN_USAGE              (0x06002000)
/** @brief User area */
# define JO_WORK_RAM_USER_PROGRAM_AND_DATA      (0x06004000)
/** @brief Symbol of the linker at the start of the engine work area (see JO_WORK_RAM_ENGINE_WORK) */
extern unsigned int                             _jo_work_start;
/** @brief Start of the engine work area (VDP1 command lists, 3D buffers, etc): after the program and its data (see jo.linker) */
# define JO_WORK_RAM_ENGINE_WORK                ((unsigned int)&_jo_work_start)
/** @brief End of the user area (the free high work RAM after the engine work area is given to jo_malloc()) */
# define JO_WORK_RAM_USER_PROGRAM_AND_DATA_END  (JO_WORK_RAM_ENGINE_WORK)
/** @brief Master CPU stack (top) */
# define JO_WORK_RAM_STACK_TOP                  (0x060FFC00)
/** @brief Master CPU stack (bottom, 16 KB, see jo.linker) */
# define JO_WORK_RAM_STACK_BOTTOM               (0x060FBC00)
/** @brief Slave CPU stack (top) */
# define JO_WORK_RAM_SLAVE_STACK_TOP            (0x06004000)

/** @brief Extended RAM cartridge identifier */
# define JO_RAM_CARTRIDGE_ID                    (*(volatile unsigned char *)0x24FFFFFF)
/** @brief Extended RAM cartridge identifier: 1 MB (8 Mbits) */
# define JO_RAM_CARTRIDGE_ID_8MBITS             (0x5a)
/** @brief Extended RAM cartridge identifier: 4 MB (32 Mbits) */
# define JO_RAM_CARTRIDGE_ID_32MBITS            (0x5c)
/** @brief Extended RAM cartridge: write 1 to enable the RAM (16 bits write) */
# define JO_RAM_CARTRIDGE_ENABLE                (*(volatile unsigned short *)0x257EFFFE)
/** @brief Extended RAM cartridge: RAM address */
# define JO_RAM_CARTRIDGE_ADDRESS               (0x22400000)
/** @brief Extended RAM cartridge 1 MB: second bank address */
# define JO_RAM_CARTRIDGE_8MBITS_BANK2_ADDRESS  (0x22600000)
/** @brief Extended RAM cartridge 1 MB: size of a bank */
# define JO_RAM_CARTRIDGE_8MBITS_BANK_SIZE      (0x80000)
/** @brief Extended RAM cartridge 4 MB: size */
# define JO_RAM_CARTRIDGE_32MBITS_SIZE          (0x400000)
/** @brief A-bus timings for the extended RAM cartridge (JO_SCU_ASR0) */
# define JO_RAM_CARTRIDGE_ASR0                  (0x23301FF0)
/** @brief A-bus refresh for the extended RAM cartridge (JO_SCU_AREF) */
# define JO_RAM_CARTRIDGE_AREF                  (0x00000013)

/** @brief A function read rarely (the loading, the creation of the objects, the menus), compiled for its size, and run from
 *  the low work RAM when the makefile has JO_COMPILE_WITH_LOW_WORK_RAM_CODE = 1 (off by default): the high work RAM it
 *  leaves goes to jo_malloc() (the data read at each frame: a read from the low work RAM takes about twice the time)
 *  @remarks Example: JO_LOW_WORK_RAM_CODE void load_level(int k) { ... }. Not for a function called at each frame: the
 *  instructions read from the low work RAM are slower too (the cache of the CPU keeps a small loop)
 *  @remarks The low work RAM free starts at JO_LOW_WORK_RAM_FREE, not at JO_WORK_RAM_LOW: jo_add_memory_zone() skips the
 *  functions there by itself, a program that writes in the low work RAM by itself must start at JO_LOW_WORK_RAM_FREE
 */
#ifdef JO_COMPILE_WITH_LOW_WORK_RAM_CODE
# define JO_LOW_WORK_RAM_CODE                   __attribute__((section("JO_LOW_WORK_RAM"), noinline, cold))
#else
# define JO_LOW_WORK_RAM_CODE                   __attribute__((cold))
#endif
/** @brief Symbol of the linker at the end of the functions JO_LOW_WORK_RAM_CODE in the low work RAM (see JO_LOW_WORK_RAM_FREE) */
extern unsigned char                            __jo_low_work_ram_end[];
#ifdef JO_PC
# define JO_LOW_WORK_RAM_FREE                   ((unsigned char *)JO_WORK_RAM_LOW)
#else
/** @brief The low work RAM free: after the functions JO_LOW_WORK_RAM_CODE (see jo.linker), JO_WORK_RAM_LOW without
 *  JO_COMPILE_WITH_LOW_WORK_RAM_CODE */
# define JO_LOW_WORK_RAM_FREE                   ((unsigned char *)__jo_low_work_ram_end)
#endif

# ifdef JO_PC // (one memory: no choice of where; and a section has another form of name on a Mac)
#  define JO_WORK_RAM_ENGINE_WORK_SECTION
# else
/** @brief Put a variable in the engine work area (not cleared by the program loader, cleared at startup) */
#  define JO_WORK_RAM_ENGINE_WORK_SECTION        __attribute__((section("JO_WORK")))
# endif
# ifdef JO_PC
#  define JO_WORK_RAM_ENGINE_WORK_ALIGNED_SECTION
# else
/** @brief Engine work area, for a buffer aligned on a big boundary (placed first: no hole in the work area) */
#  define JO_WORK_RAM_ENGINE_WORK_ALIGNED_SECTION __attribute__((section("JO_WORK_ALIGNED")))
# endif

/*
███████╗ ██████╗██╗   ██╗
██╔════╝██╔════╝██║   ██║
███████╗██║     ██║   ██║
╚════██║██║     ██║   ██║
███████║╚██████╗╚██████╔╝
╚══════╝ ╚═════╝ ╚═════╝
*/

/** @brief SCU interrupt mask register */
# define JO_SCU_IMS                 (*(volatile unsigned int *)0x25FE00A0)
/** @brief Copy of the SCU interrupt mask kept by the BIOS (SYS_GETSCUIM): the interrupt handlers of the BIOS write it to
 *  JO_SCU_IMS when they return, it must always be equal to the mask written to JO_SCU_IMS */
# define JO_BIOS_SCU_IMS            (*(volatile unsigned int *)0x06000348)
#ifdef JO_PC // (what the routine leaves: the clock, that jo/time.h reads)
# define JO_BIOS_CHANGE_SYSTEM_CLOCK(CLOCK) ((void)(*(volatile unsigned int *)0x06000324 = (CLOCK)))
#else
/** @brief Boot ROM routine that changes the system clock (SYS_CHGSYSCK): 0 = 26.8 MHz (320 and 640 pixels width), 1 = 28.6 MHz
 *  (352 and 704 pixels width). The VDPs, the SCU and the slave CPU are reset */
# define JO_BIOS_CHANGE_SYSTEM_CLOCK(CLOCK) ((**(void (**)(unsigned int))0x06000320)(CLOCK))
#endif
/** @brief System clock of the 320 and 640 pixels width modes (see JO_BIOS_CHANGE_SYSTEM_CLOCK()) */
# define JO_BIOS_SYSTEM_CLOCK_320   (0)
/** @brief System clock of the 352 and 704 pixels width modes (see JO_BIOS_CHANGE_SYSTEM_CLOCK()) */
# define JO_BIOS_SYSTEM_CLOCK_352   (1)
/** @brief SCU interrupt status register */
# define JO_SCU_IST                 (*(volatile unsigned int *)0x25FE00A4)
/** @brief SCU A-bus set register 0 (CS0 and CS1 access timings) */
# define JO_SCU_ASR0                (*(volatile unsigned int *)0x25FE00B0)
/** @brief SCU A-bus refresh register */
# define JO_SCU_AREF                (*(volatile unsigned int *)0x25FE00B8)
/** @brief SCU DMA level N (0 to 2): read address */
# define JO_SCU_DMA_READ(N)         (*(volatile unsigned int *)(0x25FE0000 + (N) * 0x20))
/** @brief SCU DMA level N (0 to 2): write address (or address of the indirect table) */
# define JO_SCU_DMA_WRITE(N)        (*(volatile unsigned int *)(0x25FE0004 + (N) * 0x20))
/** @brief SCU DMA level N (0 to 2): byte count */
# define JO_SCU_DMA_COUNT(N)        (*(volatile unsigned int *)(0x25FE0008 + (N) * 0x20))
/** @brief SCU DMA level N (0 to 2): address add (JO_SCU_DMA_ADD_READ4_WRITE2, JO_SCU_DMA_ADD_READ4_WRITE4) */
# define JO_SCU_DMA_ADD(N)          (*(volatile unsigned int *)(0x25FE000C + (N) * 0x20))
/** @brief SCU DMA level N (0 to 2): enable and start (JO_SCU_DMA_ENABLE_START, JO_SCU_DMA_ENABLE_ONLY)
 *  @warning Never start the level 2 while the level 1 runs, never write the registers of a level that runs (restrictions
 *           of the SCU: see JO_SCU_DMA_STATUS_BUSY())
 *           Note: I tested it on real hardware and never had any issues, so I consider it a best practice.
 */
# define JO_SCU_DMA_ENABLE(N)       (*(volatile unsigned int *)(0x25FE0010 + (N) * 0x20))
/** @brief SCU DMA level N (0 to 2): mode and start factor (JO_SCU_DMA_MODE_DIRECT, JO_SCU_DMA_MODE_INDIRECT, ...) */
# define JO_SCU_DMA_MODE(N)         (*(volatile unsigned int *)(0x25FE0014 + (N) * 0x20))
/** @brief SCU DMA status register */
# define JO_SCU_DMA_STATUS          (*(volatile unsigned int *)0x25FE007C)
/** @brief SCU DMA status: level N in operation or waiting. Both bits: between 2 transfers of a list, a console shows it waiting, long before the end of the
 *  list (measured). A level enabled that has not started (JO_SCU_DMA_ENABLE_ONLY) shows none of them */
# define JO_SCU_DMA_STATUS_BUSY(N)  (3 << (4 + (N) * 4))
/** @brief SCU DMA add: read address + 4, write address + 2 (B-bus: VDP1, VDP2, sound) */
# define JO_SCU_DMA_ADD_READ4_WRITE2    (0x101)
/** @brief SCU DMA enable: enabled and started */
# define JO_SCU_DMA_ENABLE_START    (0x101)
/** @brief SCU DMA mode: direct mode, started by JO_SCU_DMA_ENABLE_START */
# define JO_SCU_DMA_MODE_DIRECT     (0x00000007)
/** @brief SCU DMA mode: indirect mode (table of transfers: byte count, write address, read address | 0x80000000 for the last one)
 *  @warning No emulator shows these 2 cases, a console freezes, its reset button too:
 *           - the list or the registers of the level written before the end: wait for it with JO_SCU_DMA_STATUS_BUSY(), or clear JO_SCU_INT_DMA0_END (or the
 *             one of the level) in JO_SCU_IST before the start, then wait for it
 *           - a table that is not on a multiple of its size rounded up to a power of 2
 */
# define JO_SCU_DMA_MODE_INDIRECT   (0x01000007)
/** @brief SCU DMA indirect table: end of the table (read address of the last transfer) */
# define JO_SCU_DMA_INDIRECT_END    (0x80000000)
/** @brief SCU DMA indirect table: words of a transfer (byte count, write address, read address) */
# define JO_SCU_DMA_INDIRECT_WORDS  (3)
/** @brief SCU DMA add: read address + 4, write address + 4 (A-bus, work RAM) */
# define JO_SCU_DMA_ADD_READ4_WRITE4    (0x102)
/** @brief SCU DMA enable: enabled, started by its start factor (see the modes below) */
# define JO_SCU_DMA_ENABLE_ONLY     (0x100)
/** @brief SCU DMA mode: direct mode, started at the end of each line of the television (start factor "HBLANK-IN") */
# define JO_SCU_DMA_MODE_EACH_LINE  (0x00000002)
/** @brief SCU DMA mode: the read address goes on from a transfer to the next one (else: the same address each time) */
# define JO_SCU_DMA_MODE_KEEP_READ  (0x00010000)
/** @brief SCU DMA mode: indirect mode, started when the VDP1 ends its drawing (start factor "sprite draw end") */
# define JO_SCU_DMA_MODE_INDIRECT_SPRITE_END    (0x01000006)
#ifdef JO_PC
# define JO_SCU_ADDRESS(ADDR)       ((unsigned int)(ADDR))
#else
/** @brief Address of a memory for the SCU DMA: its physical address (without the cache bits) */
# define JO_SCU_ADDRESS(ADDR)       ((unsigned int)(ADDR) & 0x07FFFFFF)
#endif

/** @brief SCU interrupt mask bit: start of the vertical blanking */
# define JO_SCU_INT_VBLANK_IN       (1 << 0)
/** @brief SCU interrupt mask bit: end of the vertical blanking */
# define JO_SCU_INT_VBLANK_OUT      (1 << 1)
/** @brief SCU interrupt mask bit: start of the horizontal blanking */
# define JO_SCU_INT_HBLANK_IN       (1 << 2)
/** @brief SCU interrupt mask bit: SCU timer 0 */
# define JO_SCU_INT_TIMER0          (1 << 3)
/** @brief SCU interrupt mask bit: SCU timer 1 */
# define JO_SCU_INT_TIMER1          (1 << 4)
/** @brief SCU interrupt mask bit: sound request of the 68000 */
# define JO_SCU_INT_SOUND           (1 << 6)
/** @brief SCU interrupt mask bit: SMPC (system manager) */
# define JO_SCU_INT_SMPC            (1 << 7)
/** @brief SCU interrupt mask bit: end of the level 2 of the SCU DMA */
# define JO_SCU_INT_DMA2_END        (1 << 9)
/** @brief SCU interrupt mask bit: end of the level 1 of the SCU DMA */
# define JO_SCU_INT_DMA1_END        (1 << 10)
/** @brief SCU interrupt mask bit: end of the level 0 of the SCU DMA */
# define JO_SCU_INT_DMA0_END        (1 << 11)
/** @brief SCU interrupt mask bit: VDP1 end of drawing */
# define JO_SCU_INT_SPRITE_END      (1 << 13)
/** @brief SCU interrupt mask: all the interrupts */
# define JO_SCU_INT_ALL             (0x0000BFFF)

/** @brief SH-2 interrupt vector of the SCU: start of the vertical blanking */
# define JO_VECTOR_VBLANK_IN        (0x40)
/** @brief SH-2 interrupt vector of the SCU: end of the vertical blanking */
# define JO_VECTOR_VBLANK_OUT       (0x41)
/** @brief SH-2 interrupt vector of the SCU: start of the horizontal blanking */
# define JO_VECTOR_HBLANK_IN        (0x42)
/** @brief SH-2 interrupt vector of the SCU: SCU timer 0 */
# define JO_VECTOR_TIMER0           (0x43)
/** @brief SH-2 interrupt vector of the SCU: SCU timer 1 */
# define JO_VECTOR_TIMER1           (0x44)
/** @brief SH-2 interrupt vector of the SCU: sound request of the 68000 */
# define JO_VECTOR_SOUND            (0x46)
/** @brief SH-2 interrupt vector of the SCU: SMPC (system manager) */
# define JO_VECTOR_SMPC             (0x47)
/** @brief SH-2 interrupt vector of the SCU: end of the level 2 of the SCU DMA */
# define JO_VECTOR_DMA2_END         (0x49)
/** @brief SH-2 interrupt vector of the SCU: end of the level 1 of the SCU DMA */
# define JO_VECTOR_DMA1_END         (0x4A)
/** @brief SH-2 interrupt vector of the SCU: VDP1 end of drawing */
# define JO_VECTOR_SPRITE_END       (0x4D)

/*
███████╗██╗  ██╗    ██████╗
██╔════╝██║  ██║    ╚════██╗
███████╗███████║     █████╔╝
╚════██║██╔══██║    ██╔═══╝
███████║██║  ██║    ███████╗
╚══════╝╚═╝  ╚═╝    ╚══════╝
*/

#ifdef JO_PC
// (no mirror: one CPU, its cache is never seen)
# define JO_CACHE_THROUGH(ADDR)     ((unsigned int)(ADDR))
#else
/** @brief Cache-through mirror of an address (to share data between the two CPU) */
# define JO_CACHE_THROUGH(ADDR)     ((unsigned int)(ADDR) | 0x20000000)
#endif
#ifdef JO_PC
// (their own addresses can be taken by something else of the computer: put with the other registers of the Saturn)
# define JO_SH2_REGISTER(ADDR)      (0x20200000 + (ADDR))
#else
/** @brief A register of the SH-2, from the last 16 bits of its address */
# define JO_SH2_REGISTER(ADDR)      (0xFFFF0000 + (ADDR))
#endif
/** @brief Cache control register */
# define JO_SH2_CCR                 (*(volatile unsigned char *)JO_SH2_REGISTER(0xFE92))
/** @brief CCR: cache enabled */
# define JO_SH2_CCR_CACHE_ENABLE    (1 << 0)
/** @brief CCR: cache purge (all entries invalidated) */
# define JO_SH2_CCR_CACHE_PURGE     (1 << 4)
/** @brief CCR: two-way mode: the ways 0 and 1 of the cache become a RAM (see jo_cpu_set_cache_ram()) */
# define JO_SH2_CCR_TWO_WAY_MODE    (1 << 3)
#ifdef JO_PC
# define JO_SH2_CACHE_RAM           (0x20300000)
#else
/** @brief The RAM of the cache of the CPU in two-way mode (see jo_cpu_set_cache_ram()) */
# define JO_SH2_CACHE_RAM           (0xC0000000)
#endif
/** @brief Bytes of the RAM of the cache in two-way mode */
# define JO_SH2_CACHE_RAM_SIZE      (2048)

/** @brief A variable shared by the 2 CPU, read or written through its cache-through mirror (each CPU has its own cache:
 *  a value the other CPU wrote may be older in it): JO_SHARED(count) += 1;
 *  @param VAR Variable (an lvalue) */
# define JO_SHARED(VAR)             (*(volatile __typeof__(VAR) *)JO_CACHE_THROUGH(&(VAR)))

/** @brief Purge the whole cache of the CPU that calls it: the data the other CPU wrote are read again from the memory
 *  (the cache is write-through: nothing is lost; the cache is disabled while it is purged)
 *  @remarks About 4 KB of data (tables, code) read again into the cache after it */
static  __jo_force_inline void      jo_cpu_cache_purge(void)
{
    unsigned char                   ccr;

    ccr = JO_SH2_CCR;
    JO_SH2_CCR = (unsigned char)(ccr & ~JO_SH2_CCR_CACHE_ENABLE);
    JO_SH2_CCR = (unsigned char)((ccr & ~JO_SH2_CCR_CACHE_ENABLE) | JO_SH2_CCR_CACHE_PURGE);
    JO_SH2_CCR = ccr;
}

/** @brief Half of the cache of the CPU that calls it used as a RAM: JO_SH2_CACHE_RAM_SIZE bytes at JO_SH2_CACHE_RAM, read
 *  and written without a bus access and without a cache miss (a table read in a hot loop, the data of a small routine)
 *  @param enabled true: the two-way mode (the cache keeps 2 KB), false: the whole cache (4 KB)
 *  @remarks Each CPU has its own RAM: call it on the CPU that uses it (the slave CPU: in one of its jobs), after
 *  jo_core_init(). The other CPU and the cache-through mirror do not see it. The engine does not use it
 *  @remarks jo_cpu_cache_purge() keeps the mode and the content of the RAM (checked in Mednafen, not on a console)
 *  @warning The cache is half as big while it is on: the code and the data of the rest of the frame miss more often.
 *  Measure the whole frame with and without it (see profile.h), not the loop alone
 *  @code
 *  jo_cpu_set_cache_ram(true);
 *  jo_memcpy((void *)JO_SH2_CACHE_RAM, table, sizeof(table));
 *  @endcode
 */
static  __jo_force_inline void      jo_cpu_set_cache_ram(const bool enabled)
{
    const unsigned char             mode = (unsigned char)(enabled ? JO_SH2_CCR_TWO_WAY_MODE : 0);

    JO_SH2_CCR = mode;
    JO_SH2_CCR = (unsigned char)(mode | JO_SH2_CCR_CACHE_PURGE);
    JO_SH2_CCR = (unsigned char)(mode | JO_SH2_CCR_CACHE_ENABLE);
}
/** @brief Status register: interrupt mask bits (level 15 = all interrupts masked) */
# define JO_SH2_SR_INTERRUPT_MASK   (0xF0)
/** @brief Status register: all interrupts enabled */
# define JO_SH2_SR_INTERRUPTS_ON    (0x00)
/** @brief Free running timer: interrupt enable register */
# define JO_SH2_FRT_TIER            (*(volatile unsigned char *)JO_SH2_REGISTER(0xFE10))
/** @brief Free running timer: control/status register */
# define JO_SH2_FRT_FTCSR           (*(volatile unsigned char *)JO_SH2_REGISTER(0xFE11))
/** @brief TIER: all FRT interrupts disabled (bit 0 is always 1) */
# define JO_SH2_FRT_TIER_NO_INTERRUPT   (1 << 0)
/** @brief FTCSR: input capture flag */
# define JO_SH2_FRT_FTCSR_ICF       (1 << 7)
/** @brief FTCSR: output compare flag A */
# define JO_SH2_FRT_FTCSR_OCFA      (1 << 3)
/** @brief TIER: input capture interrupt enabled */
# define JO_SH2_FRT_TIER_ICIE       (1 << 7)
/** @brief TIER: output compare interrupt A enabled */
# define JO_SH2_FRT_TIER_OCIAE      (1 << 3)
/** @brief Free running timer: output compare register A (high byte, see JO_SH2_FRT_TOCR)  */
# define JO_SH2_FRT_OCRAH           (*(volatile unsigned char *)JO_SH2_REGISTER(0xFE14))
/** @brief Free running timer: output compare register A (low byte, written last) */
# define JO_SH2_FRT_OCRAL           (*(volatile unsigned char *)JO_SH2_REGISTER(0xFE15))
/** @brief Free running timer: timer output compare control register */
# define JO_SH2_FRT_TOCR            (*(volatile unsigned char *)JO_SH2_REGISTER(0xFE17))
/** @brief TOCR: output compare register A selected (bits 7 to 5 are always 1) */
# define JO_SH2_FRT_TOCR_OCRA       (0xE0)
/** @brief Interrupt controller: interrupt priority level setting register B (bits 11 to 8: free running timer) */
# define JO_SH2_IPRB                (*(volatile unsigned short *)JO_SH2_REGISTER(0xFE60))
/** @brief Interrupt controller: vector number setting register C (bits 6 to 0: free running timer output compare) */
# define JO_SH2_VCRC                (*(volatile unsigned short *)JO_SH2_REGISTER(0xFE66))
/* The division unit. JO_SH2_QUOTIENT: the result, read after a write to JO_SH2_DVDNTL started the division (the same
   register on the Saturn; a PC computes it when it is read) */
#ifdef JO_PC
# define JO_SH2_DVSR                (__jo_pc_divider.divisor)
# define JO_SH2_DVDNTH              (__jo_pc_divider.high)
# define JO_SH2_DVDNTL              (__jo_pc_divider.low)
# define JO_SH2_QUOTIENT            (__jo_pc_div64(__jo_pc_divider.high, __jo_pc_divider.low, __jo_pc_divider.divisor))
# define JO_SH2_START_DIV32(X)      (__jo_pc_divider.low = (X), __jo_pc_divider.high = __jo_pc_divider.low >> 31)
#else
/** @brief Division unit: divisor register */
# define JO_SH2_DVSR                (*(volatile int *)JO_SH2_REGISTER(0xFF00))
/** @brief Division unit: dividend register (32 bits division) */
# define JO_SH2_DVDNT               (*(volatile int *)JO_SH2_REGISTER(0xFF04))
/** @brief Division unit: dividend register high (64 bits division) */
# define JO_SH2_DVDNTH              (*(volatile int *)JO_SH2_REGISTER(0xFF10))
/** @brief Division unit: dividend register low (64 bits division, writing starts the division, the quotient is read here) */
# define JO_SH2_DVDNTL              (*(volatile int *)JO_SH2_REGISTER(0xFF14))
# define JO_SH2_QUOTIENT            (JO_SH2_DVDNTL)
# define JO_SH2_START_DIV32(X)      (JO_SH2_DVDNT = (X))
#endif

/** @brief A pause of about 40 cycles in a busy wait loop of a CPU that has nothing to do: the CPU waits for a division
 *  of its division unit, without any access to the bus (the other CPU, the DMA and the VDP use it meanwhile)
 *  @remarks while (!JO_SHARED(done)) jo_cpu_pause(); in a loop of the game that waits for the slave CPU, the VBLANK, the
 *  CD drive... Mednafen emulates the wait of the division without running instructions: a game that waits a lot runs
 *  faster in the emulator (a game measured at 186 then 193 % of the real time). SLEEP would do it too, but most
 *  emulators get it wrong
 *  @warning The division unit is changed: never between the start of a division and the read of its quotient (the
 *  interrupts of the engine save and restore it) */
static  __jo_force_inline void      jo_cpu_pause(void)
{
#ifdef JO_PC
    __jo_pc_pause();
#else
    JO_SH2_DVSR = 1;
    // (writing the dividend starts the division, reading the quotient waits for its end)
    JO_SH2_DVDNT = 0;
    (void)JO_SH2_DVDNT;
#endif
}
/** @brief DMA controller channel 0: source address */
# define JO_SH2_SAR0                (*(volatile unsigned int *)JO_SH2_REGISTER(0xFF80))
/** @brief DMA controller channel 0: destination address */
# define JO_SH2_DAR0                (*(volatile unsigned int *)JO_SH2_REGISTER(0xFF84))
/** @brief DMA controller channel 0: transfer count (in transfer units) */
# define JO_SH2_TCR0                (*(volatile unsigned int *)JO_SH2_REGISTER(0xFF88))
/** @brief DMA controller channel 0: channel control register */
# define JO_SH2_CHCR0               (*(volatile unsigned int *)JO_SH2_REGISTER(0xFF8C))
/** @brief DMA controller: operation register */
# define JO_SH2_DMAOR               (*(volatile unsigned int *)JO_SH2_REGISTER(0xFFB0))
/** @brief CHCR: destination address incremented */
# define JO_SH2_CHCR_DEST_INCREMENT (1 << 14)
/** @brief CHCR: source address incremented */
# define JO_SH2_CHCR_SRC_INCREMENT  (1 << 12)
/** @brief CHCR: transfer unit (byte) */
# define JO_SH2_CHCR_SIZE_8         (0 << 10)
/** @brief CHCR: transfer unit (word) */
# define JO_SH2_CHCR_SIZE_16        (1 << 10)
/** @brief CHCR: transfer unit (long word) */
# define JO_SH2_CHCR_SIZE_32        (2 << 10)
/** @brief CHCR: auto request (the transfer starts as soon as the channel is enabled, cycle steal mode) */
# define JO_SH2_CHCR_AUTO_REQUEST   (1 << 9)
/** @brief CHCR: transfer end flag */
# define JO_SH2_CHCR_TRANSFER_END   (1 << 1)
/** @brief CHCR: channel enabled */
# define JO_SH2_CHCR_ENABLE         (1 << 0)
/** @brief DMAOR: DMA enabled for all the channels */
# define JO_SH2_DMAOR_ENABLE        (1 << 0)
# ifndef JO_PC
/** @brief Cache: associative purge of the line of an address (write 0 at JO_SH2_CACHE_PURGE_AREA | address) */
#  define JO_SH2_CACHE_PURGE_AREA   (0x40000000)
# else
/* (no cache to purge: AREA | address is a place of its own, whatever the address) */
#  define JO_SH2_CACHE_PURGE_AREA   1 ? (unsigned int)(__SIZE_TYPE__)&__jo_pc_purged : 0
# endif
/** @brief Cache: line size */
# define JO_SH2_CACHE_LINE_SIZE     (16)
/** @brief Cache: size (bytes) */
# define JO_SH2_CACHE_SIZE          (4096)

/*
███████╗ ██████╗███████╗██████╗
██╔════╝██╔════╝██╔════╝██╔══██╗
███████╗██║     ███████╗██████╔╝
╚════██║██║     ╚════██║██╔═══╝
███████║╚██████╗███████║██║
╚══════╝ ╚═════╝╚══════╝╚═╝
*/

/** @brief Sound RAM (512 kilobytes) */
# define JO_SOUND_RAM               (0x25A00000)
/** @brief SCSP slot register */
# define JO_SCSP_SLOT(SLOT, OFFSET) (*(volatile unsigned short *)(0x25B00000 + ((SLOT) << 5) + (OFFSET)))
/** @brief SCSP common control register */
# define JO_SCSP_COMMON(OFFSET)     (*(volatile unsigned short *)(0x25B00400 + (OFFSET)))

/** @brief SCSP slot count */
# define JO_SCSP_SLOT_COUNT                 (32)

/*
** SCSP slot registers (offset in bytes)
*/
/** @brief Key on, loop control, 8 bits PCM, start address (high bits) */
# define JO_SCSP_SLOT_CONTROL               (0x00)
/** @brief Start address (low 16 bits) */
# define JO_SCSP_SLOT_START_ADDRESS         (0x02)
/** @brief Loop start address (in samples) */
# define JO_SCSP_SLOT_LOOP_START            (0x04)
/** @brief Loop end address (in samples) */
# define JO_SCSP_SLOT_LOOP_END              (0x06)
/** @brief Envelope: decay 2 rate, decay 1 rate, attack rate */
# define JO_SCSP_SLOT_ENVELOPE_ATTACK       (0x08)
/** @brief Envelope: key rate scaling, decay level, release rate */
# define JO_SCSP_SLOT_ENVELOPE_RELEASE      (0x0A)
/** @brief Total level (attenuation) */
# define JO_SCSP_SLOT_TOTAL_LEVEL           (0x0C)
/** @brief Modulation */
# define JO_SCSP_SLOT_MODULATION            (0x0E)
/** @brief Pitch (octave and frequency number) */
# define JO_SCSP_SLOT_PITCH                 (0x10)
/** @brief LFO */
# define JO_SCSP_SLOT_LFO                   (0x12)
/** @brief DSP input */
# define JO_SCSP_SLOT_DSP_INPUT             (0x14)
/** @brief Direct and effect send levels and pans */
# define JO_SCSP_SLOT_MIXER                 (0x16)

/*
** JO_SCSP_SLOT_CONTROL fields
*/
/** @brief Execute key on/off for all slots */
# define JO_SCSP_KEY_ON_EXECUTE             (1 << 12)
/** @brief Key on */
# define JO_SCSP_KEY_ON                     (1 << 11)
/** @brief Bits not related to the key on/off */
# define JO_SCSP_KEY_MASK                   (0x07FF)
/** @brief Normal loop */
# define JO_SCSP_LOOP_NORMAL                (1 << 5)
/** @brief 8 bits PCM (16 bits otherwise) */
# define JO_SCSP_PCM_8BITS                  (1 << 4)
/** @brief Start address high bits (address >> 16) */
# define JO_SCSP_START_ADDRESS_HIGH(ADDR)   (((ADDR) >> 16) & 0xF)
/** @brief Start address low bits */
# define JO_SCSP_START_ADDRESS_LOW(ADDR)    ((ADDR) & 0xFFFF)

/** @brief Sound source: the noise generator (SSCTL = 1) instead of the sound RAM */
# define JO_SCSP_SOURCE_NOISE               (1 << 7)

/** @brief Envelope register 0x08: decay 2 rate (bits 15-11), decay 1 rate (bits 10-6), attack rate (bits 4-0) */
# define JO_SCSP_ENVELOPE_ATTACK(AR, D1R, D2R) ((((D2R) & 0x1F) << 11) | (((D1R) & 0x1F) << 6) | ((AR) & 0x1F))
/** @brief Envelope register 0x0A: no key rate scaling (KRS = 0xF: the rates don't depend on the pitch), decay level 0,
 *  release rate */
# define JO_SCSP_ENVELOPE_RELEASE(RR)       ((0xF << 10) | ((RR) & 0x1F))
/** @brief Modulation register: modulation level (MDL, 0 to 15: 5 and more modulate), the 2 inputs (MDXSL, MDYSL: the
 *  stack of the outputs of the slots: 32 + n is the slot + n, one sample before) */
# define JO_SCSP_MODULATION(MDL, X, Y)      ((((MDL) & 0xF) << 12) | (((X) & 0x3F) << 6) | ((Y) & 0x3F))
/** @brief LFO register: frequency (LFOF: 0 to 31, 0.17 to 96 Hz), the waveform and the depth of the amplitude LFO */
# define JO_SCSP_LFO(LFOF, ALFOWS, ALFOS)   ((((LFOF) & 0x1F) << 10) | (((ALFOWS) & 3) << 3) | ((ALFOS) & 7))
/** @brief LFO waveform: triangle */
# define JO_SCSP_LFO_TRIANGLE               (2)
/** @brief DSP input register: the mix of the DSP the slot goes to (ISEL, 0 to 15) and its level (IMXL: 0 none, 1 to 7:
 *  -36 to 0 dB) */
# define JO_SCSP_DSP_SEND(ISEL, IMXL)       ((((ISEL) & 0xF) << 3) | ((IMXL) & 7))

/** @brief Envelope: attack rate maximum (no attack) */
# define JO_SCSP_ATTACK_RATE_MAX            (0x1F)
/** @brief Envelope: release rate maximum (immediate release) */
# define JO_SCSP_RELEASE_RATE_MAX           (0x1F)

/** @brief Pitch register value
 *  @param OCT Octave (-8 to 7)
 *  @param FNS Frequency number (0 to 1023): frequency = 44100 * 2^OCT * (1 + FNS / 1024)
 */
# define JO_SCSP_PITCH(OCT, FNS)            ((((OCT) & 0xF) << 11) | ((FNS) & 0x3FF))
/** @brief Maximum frequency number */
# define JO_SCSP_FNS_MAX                    (1023)
/** @brief Frequency number count per octave */
# define JO_SCSP_FNS_PER_OCTAVE             (1024)
/** @brief Sampling rate at octave 0 and frequency number 0 (Hz) */
# define JO_SCSP_BASE_SAMPLING_RATE         (44100)
/** @brief Total level register value (attenuation) from a volume
 *  @param VOLUME 0 (silent) to 127 (max)
 *  @remarks The register counts steps of 0.375 dB: a step of VOLUME is 0.75 dB, 8 steps less about half the amplitude
 *  (-6 dB)
 */
# define JO_SCSP_TOTAL_LEVEL(VOLUME)        (((127 - ((VOLUME) & 127)) << 1) & 0xFF)

/*
** JO_SCSP_SLOT_MIXER fields
*/
/** @brief Direct send level (0 to 7) */
# define JO_SCSP_DIRECT_LEVEL(LEVEL)        ((LEVEL) << 13)
/** @brief Direct pan (5 bits, see JO_SCSP_PAN_xxx) */
# define JO_SCSP_DIRECT_PAN(PAN)            (((PAN) & 0x1F) << 8)
/** @brief Effect send level (0 to 7) */
# define JO_SCSP_EFFECT_LEVEL(LEVEL)        ((LEVEL) << 5)
/** @brief Effect pan (5 bits, see JO_SCSP_PAN_xxx) */
# define JO_SCSP_EFFECT_PAN(PAN)            ((PAN) & 0x1F)
/** @brief Pan: center */
# define JO_SCSP_PAN_CENTER                 (0x00)
/** @brief Pan: left side flag (bits 3-0: attenuation of the other side) */
# define JO_SCSP_PAN_LEFT_SIDE              (0x10)
/** @brief Pan: full right */
# define JO_SCSP_PAN_RIGHT                  (0x0F)
/** @brief Pan: full left */
# define JO_SCSP_PAN_LEFT                   (0x1F)
/** @brief Maximum send level */
# define JO_SCSP_LEVEL_MAX                  (7)

/** @brief Slot used for the CD audio left channel (EXTS input) */
# define JO_SCSP_CDDA_LEFT_SLOT             (16)
/** @brief Slot used for the CD audio right channel (EXTS input) */
# define JO_SCSP_CDDA_RIGHT_SLOT            (17)

/*
** SCSP common registers
*/
/** @brief Master volume register (MVOL bits 0-3, 16 bits DAC, 4 Mbits sound RAM) */
# define JO_SCSP_COMMON_MASTER_VOLUME       (0x00)
/** @brief Ring buffer of the DSP: its length (bits 8-7: 8K, 16K, 32K, 64K words) and its address (bits 6-0: 8 KB units) */
# define JO_SCSP_COMMON_RING_BUFFER         (0x02)
/** @brief Monitor register: the slot monitored (MSLC, bits 15-11, written) and the 4096 samples block it plays (CA, bits
 *  10-7, read) */
# define JO_SCSP_COMMON_MONITOR             (0x08)
/** @brief The interrupts of the SCSP pending for the main CPU (MCIPD; the bits are set even when the interrupt isn't
 *  enabled) */
# define JO_SCSP_COMMON_MAIN_INTERRUPT_PENDING  (0x2C)
/** @brief Reset of the interrupts of the SCSP pending for the main CPU (MCIRE: a bit written to 1 clears it in MCIPD) */
# define JO_SCSP_COMMON_MAIN_INTERRUPT_RESET    (0x2E)
/** @brief Interrupt of the SCSP at each sample (44.1 kHz; bit of MCIPD and MCIRE) */
# define JO_SCSP_INTERRUPT_SAMPLE           (1 << 10)
/** @brief The slot monitored (JO_SCSP_COMMON_MONITOR) */
# define JO_SCSP_MONITOR_SLOT(SLOT)         ((unsigned short)((SLOT) << 11))
/** @brief The 4096 samples block played by the slot monitored (JO_SCSP_COMMON_MONITOR) */
# define JO_SCSP_MONITOR_BLOCK(VALUE)       (((VALUE) >> 7) & 0xF)
/** @brief The registers of the DSP of the SCSP: coefficients (0x700), memory addresses (0x780), program (0x800, 128
 *  steps of 4 words) */
# define JO_SCSP_DSP_AREA                   (0x25B00700)
/** @brief Size of the registers of the DSP of the SCSP (JO_SCSP_DSP_AREA) */
# define JO_SCSP_DSP_AREA_SIZE              (0x500)
/** @brief The coefficients of the DSP (64 words: 13 bits, bits 15-3), offset in JO_SCSP_DSP_AREA */
# define JO_SCSP_DSP_COEF                   (0x000)
/** @brief The memory addresses of the DSP (32 words), offset in JO_SCSP_DSP_AREA */
# define JO_SCSP_DSP_ADDRESS                (0x080)
/** @brief The program of the DSP (128 steps of 4 words), offset in JO_SCSP_DSP_AREA */
# define JO_SCSP_DSP_PROGRAM                (0x100)
/** @brief 0 in the float format of the ring buffer of the DSP (exponent 12; 0x0000 is +0.5) */
# define JO_SCSP_DSP_FLOAT_ZERO             (0x6000)
/** @brief The ring buffer register (JO_SCSP_COMMON_RING_BUFFER)
 *  @param WORDS Length: 8192, 16384, 32768 or 65536 words
 *  @param ADDR Address in the sound RAM (8 KB aligned)
 */
# define JO_SCSP_RING_BUFFER(WORDS, ADDR)   ((((WORDS) >= 65536 ? 3 : (WORDS) >= 32768 ? 2 : (WORDS) >= 16384 ? 1 : 0) << 7) | (((ADDR) >> 13) & 0x7F))
/** @brief Register 0x400: the sound RAM of 4 Mbits (512 KB). Without it the SCSP addresses 2 Mbits (256 KB): the slots and
 *  the DSP read and write the upper half in the lower half (Yabause, Kronos: the sounds placed above 256 KB (the resident
 *  ones), and the samples under the ring buffer of the DSP, were silent) */
# define JO_SCSP_MEMORY_4MBITS              (0x0200)
/** @brief Master volume bits */
# define JO_SCSP_MASTER_VOLUME_MASK         (0x000F)
/** @brief Maximum master volume */
# define JO_SCSP_MASTER_VOLUME_MAX          (0x000F)

/*
██╗  ██╗███████╗██╗     ██████╗ ███████╗██████╗ ███████╗
██║  ██║██╔════╝██║     ██╔══██╗██╔════╝██╔══██╗██╔════╝
███████║█████╗  ██║     ██████╔╝█████╗  ██████╔╝███████╗
██╔══██║██╔══╝  ██║     ██╔═══╝ ██╔══╝  ██╔══██╗╚════██║
██║  ██║███████╗███████╗██║     ███████╗██║  ██║███████║
╚═╝  ╚═╝╚══════╝╚══════╝╚═╝     ╚══════╝╚═╝  ╚═╝╚══════╝

*/

/** @brief The bits of an address that tell its memory (the cache-through mirror 0x2... gives the same memory) */
# define JO_MEMORY_AREA_MASK                        (0x0FF00000)

/** @brief Check if the pointer is in the high work RAM, the fastest memory of the CPUs (cached or not)
 *  @param PTR Pointer
 */
# define JO_IS_PTR_IN_HIGH_WORK_RAM(PTR)            ((((unsigned int)(PTR)) & JO_MEMORY_AREA_MASK) == JO_WORK_RAM_HIGH)

/** @brief The memories and the registers on the B-bus: the sound, the VDP1, the VDP2 (cached or not) */
# define JO_B_BUS                                   (0x05A00000u)
# define JO_B_BUS_END                               (0x05FE0000u)

/** @brief Check if the pointer is on the B-bus
 *  @param PTR Pointer
 */
# define JO_IS_PTR_IN_B_BUS(PTR)                    ((((unsigned int)(PTR)) & 0x07FFFFFFu) - JO_B_BUS < JO_B_BUS_END - JO_B_BUS)

#ifdef JO_PC
// (the program is out of the Work RAM, always)
# define JO_IS_PTR_INSIDE_USER_RAM_AREA(PTR)        ((void)(PTR), 1)
#else
/** @brief Check if the pointer is inside user area WORK RAM
 *  @param PTR Pointer
 */
# define JO_IS_PTR_INSIDE_USER_RAM_AREA(PTR)        (((unsigned int)(PTR)) >= JO_WORK_RAM_USER_PROGRAM_AND_DATA && \
                                                    ((unsigned int)(PTR)) < JO_WORK_RAM_USER_PROGRAM_AND_DATA_END)
#endif

/** @brief Check if the array is inside user area WORK RAM
 *  @param ARRAY An array like char[256]
 */
# define JO_IS_ARRAY_INSIDE_USER_RAM_AREA(ARRAY)    (JO_IS_PTR_INSIDE_USER_RAM_AREA((unsigned char *)ARRAY) && \
                                                    JO_IS_PTR_INSIDE_USER_RAM_AREA(((unsigned char *)ARRAY) + sizeof(ARRAY)))

#ifdef __cplusplus
}
#endif

#endif /* !__JO_SEGA_SATURN_H__ */

/*
** END OF FILE
*/
