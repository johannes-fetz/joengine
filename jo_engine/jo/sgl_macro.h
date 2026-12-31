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

/** @file sgl_macro.h
 *  @author Johannes Fetz
 *
 *  @brief The commands of a map for slExtendScroll() (see jo/sgl.h), as the header sl_macro.h of the SGL gives them
 *  @bug No known bugs
 *
 *  @remarks Not included by jo.h, their names are short words: only in the files that hold such maps
 *  @code
 *  static const Uint8  map[] = {Fill(64 * 64, SKY), Skip2(64 * 20), BlockInc(8, 4, HOUSE), Skip(8), BlockInc(8, 4, HOUSE), End()};
 *  @endcode
 *  @remarks A cell is 2 bytes, a line of the map 64 cells. A command writes from the current cell, and the next one goes on after what
 *  it wrote. A number from 0 to 127 in the place of a command is a cell kept by Stock()
 */

#ifndef __JO_SGL_MACRO_H__
# define __JO_SGL_MACRO_H__

/** @brief The commands, in the order of their numbers */
enum
{
    JO_SGL_MAP_END,
    JO_SGL_MAP_LOCATE_A0,
    JO_SGL_MAP_LOCATE_A1,
    JO_SGL_MAP_LOCATE_B0,
    JO_SGL_MAP_LOCATE_B1,
    JO_SGL_MAP_SET,
    JO_SGL_MAP_STOCK,
    JO_SGL_MAP_SAME,
    JO_SGL_MAP_INC,
    JO_SGL_MAP_INC2,
    JO_SGL_MAP_DEC,
    JO_SGL_MAP_DEC2,
    JO_SGL_MAP_VLINE,
    JO_SGL_MAP_VLINE_MINUS,
    JO_SGL_MAP_SKIP,
    JO_SGL_MAP_SKIP2,
    JO_SGL_MAP_COPY,
    JO_SGL_MAP_REL_COPY,
    JO_SGL_MAP_FILL,
    JO_SGL_MAP_BRA,
    JO_SGL_MAP_BSR,
    JO_SGL_MAP_RTS,
    JO_SGL_MAP_BLOCK,
    JO_SGL_MAP_BLOCK_INC,
    JO_SGL_MAP_BLOCK_INC2,
    JO_SGL_MAP_ONE,
    JO_SGL_MAP_HIGH,
    JO_SGL_MAP_BLOCK_FILL,
    JO_SGL_MAP_ADD
};

/** @brief The byte of a command (below: a cell of Stock()) */
# define JO_SGL_MAP_FIRST_COMMAND       (0x80)
# define JO_SGL_MAP_COMMAND_SHIFT       (2)
# define JO_SGL_MAP_COMMAND(NUMBER)     (JO_SGL_MAP_FIRST_COMMAND + ((NUMBER) << JO_SGL_MAP_COMMAND_SHIFT))
/** @brief A number in 2 bytes, and a place in a bank of the VRAM in cells */
# define JO_SGL_MAP_WORD(VALUE)         (((VALUE) >> 8) & 0xff), ((VALUE) & 0xff)
# define JO_SGL_MAP_PLACE(ADDRESS)      JO_SGL_MAP_WORD(((ADDRESS) & 0x1fffe) >> 1)

/** @brief The end of the map */
# define End()                          JO_SGL_MAP_COMMAND(JO_SGL_MAP_END)
/** @brief Go to an address of a bank of the VRAM */
# define LocateA0(ADDRESS)              JO_SGL_MAP_COMMAND(JO_SGL_MAP_LOCATE_A0), JO_SGL_MAP_PLACE(ADDRESS)
# define LocateA1(ADDRESS)              JO_SGL_MAP_COMMAND(JO_SGL_MAP_LOCATE_A1), JO_SGL_MAP_PLACE(ADDRESS)
# define LocateB0(ADDRESS)              JO_SGL_MAP_COMMAND(JO_SGL_MAP_LOCATE_B0), JO_SGL_MAP_PLACE(ADDRESS)
# define LocateB1(ADDRESS)              JO_SGL_MAP_COMMAND(JO_SGL_MAP_LOCATE_B1), JO_SGL_MAP_PLACE(ADDRESS)
/** @brief Go forward or backward: -128 to 127 cells, or -32768 to 32767 */
# define Skip(CELLS)                    JO_SGL_MAP_COMMAND(JO_SGL_MAP_SKIP), ((CELLS) & 0xff)
# define Skip2(CELLS)                   JO_SGL_MAP_COMMAND(JO_SGL_MAP_SKIP2), JO_SGL_MAP_WORD(CELLS)
/** @brief Cells as they are: COUNT of them follow (Char1() to Char8()). Stock(): kept too, 128 at most in a map */
# define Set(COUNT)                     JO_SGL_MAP_COMMAND(JO_SGL_MAP_SET), (COUNT) - 1
# define Stock(COUNT)                   JO_SGL_MAP_COMMAND(JO_SGL_MAP_STOCK), (COUNT) - 1
# define One(CELL)                      JO_SGL_MAP_COMMAND(JO_SGL_MAP_ONE), JO_SGL_MAP_WORD(CELL)
/** @brief The same cell 1 to 256 times. Fill(): 1 to 65536 times, and the current cell stays the first one */
# define Same(COUNT, CELL)              JO_SGL_MAP_COMMAND(JO_SGL_MAP_SAME), (COUNT) - 1, JO_SGL_MAP_WORD(CELL)
# define Fill(COUNT, CELL)              JO_SGL_MAP_COMMAND(JO_SGL_MAP_FILL), JO_SGL_MAP_WORD((COUNT) - 1), JO_SGL_MAP_WORD(CELL)
/** @brief Cells whose number goes by +1, +2, -1, -2, or by STEP (-128 to 127) */
# define Inc(COUNT, CELL)               JO_SGL_MAP_COMMAND(JO_SGL_MAP_INC), (COUNT) - 1, JO_SGL_MAP_WORD(CELL)
# define Inc2(COUNT, CELL)              JO_SGL_MAP_COMMAND(JO_SGL_MAP_INC2), (COUNT) - 1, JO_SGL_MAP_WORD(CELL)
# define Dec(COUNT, CELL)               JO_SGL_MAP_COMMAND(JO_SGL_MAP_DEC), (COUNT) - 1, JO_SGL_MAP_WORD(CELL)
# define Dec2(COUNT, CELL)              JO_SGL_MAP_COMMAND(JO_SGL_MAP_DEC2), (COUNT) - 1, JO_SGL_MAP_WORD(CELL)
# define Add(COUNT, STEP, CELL)         JO_SGL_MAP_COMMAND(JO_SGL_MAP_ADD), (COUNT) - 1, ((STEP) & 0xff), JO_SGL_MAP_WORD(CELL)
/** @brief A column of the same cell, down or up. The current cell is then the next one of the column */
# define Vline(COUNT, CELL)             JO_SGL_MAP_COMMAND(JO_SGL_MAP_VLINE), (COUNT) - 1, JO_SGL_MAP_WORD(CELL)
# define VlineMinus(COUNT, CELL)        JO_SGL_MAP_COMMAND(JO_SGL_MAP_VLINE_MINUS), (COUNT) - 1, JO_SGL_MAP_WORD(CELL)
/** @brief A rectangle, line by line: its cells follow, or the same one, or numbers that go by +1 or +2. The current cell is then the
 *  one at the right of its first line */
# define Block(WIDTH, HEIGHT)           JO_SGL_MAP_COMMAND(JO_SGL_MAP_BLOCK), (WIDTH) - 1, (HEIGHT) - 1
# define BlockFill(WIDTH, HEIGHT, CELL) JO_SGL_MAP_COMMAND(JO_SGL_MAP_BLOCK_FILL), (WIDTH) - 1, (HEIGHT) - 1, JO_SGL_MAP_WORD(CELL)
# define BlockInc(WIDTH, HEIGHT, CELL)  JO_SGL_MAP_COMMAND(JO_SGL_MAP_BLOCK_INC), (WIDTH) - 1, (HEIGHT) - 1, JO_SGL_MAP_WORD(CELL)
# define BlockInc2(WIDTH, HEIGHT, CELL) JO_SGL_MAP_COMMAND(JO_SGL_MAP_BLOCK_INC2), (WIDTH) - 1, (HEIGHT) - 1, JO_SGL_MAP_WORD(CELL)
/** @brief Cells already written: from an address of the VRAM (a multiple of 512: the low bits count double, as in the SGL), or from
 *  OFFSET cells after the current one (below 0: before) */
# define Copy(ADDRESS, COUNT)           JO_SGL_MAP_COMMAND(JO_SGL_MAP_COPY), (((ADDRESS) >> 17) & 0xff), (((ADDRESS) >> 9) & 0xff), ((ADDRESS) & 0xff), (COUNT) - 1
# define RelCopy(OFFSET, COUNT)         JO_SGL_MAP_COMMAND(JO_SGL_MAP_REL_COPY), JO_SGL_MAP_WORD(OFFSET), (COUNT) - 1
/** @brief COUNT cells with the same high byte: CELL, then the low bytes of the next ones (LChar1() to LChar8()) */
# define High(COUNT, CELL)              JO_SGL_MAP_COMMAND(JO_SGL_MAP_HIGH), (COUNT) - 1, JO_SGL_MAP_WORD(CELL)
/** @brief Go on reading BYTES after this command. Bsr(): until Rts(), then after the Bsr() (one inside another: no) */
# define Bra(BYTES)                     JO_SGL_MAP_COMMAND(JO_SGL_MAP_BRA), JO_SGL_MAP_WORD(BYTES)
# define Bsr(BYTES)                     JO_SGL_MAP_COMMAND(JO_SGL_MAP_BSR), JO_SGL_MAP_WORD(BYTES)
# define Rts()                          JO_SGL_MAP_COMMAND(JO_SGL_MAP_RTS)

/** @brief The cells of Set(), Stock() and Block() */
# define Char1(C1)                  JO_SGL_MAP_WORD(C1)
# define Char2(C1, C2)                                          Char1(C1), Char1(C2)
# define Char3(C1, C2, C3)                                      Char2(C1, C2), Char1(C3)
# define Char4(C1, C2, C3, C4)                                  Char3(C1, C2, C3), Char1(C4)
# define Char5(C1, C2, C3, C4, C5)                              Char4(C1, C2, C3, C4), Char1(C5)
# define Char6(C1, C2, C3, C4, C5, C6)                          Char5(C1, C2, C3, C4, C5), Char1(C6)
# define Char7(C1, C2, C3, C4, C5, C6, C7)                      Char6(C1, C2, C3, C4, C5, C6), Char1(C7)
# define Char8(C1, C2, C3, C4, C5, C6, C7, C8)                  Char7(C1, C2, C3, C4, C5, C6, C7), Char1(C8)
/** @brief The low bytes of High() */
# define LChar1(C1)                 ((C1) & 0xff)
# define LChar2(C1, C2)                                         LChar1(C1), LChar1(C2)
# define LChar3(C1, C2, C3)                                     LChar2(C1, C2), LChar1(C3)
# define LChar4(C1, C2, C3, C4)                                 LChar3(C1, C2, C3), LChar1(C4)
# define LChar5(C1, C2, C3, C4, C5)                             LChar4(C1, C2, C3, C4), LChar1(C5)
# define LChar6(C1, C2, C3, C4, C5, C6)                         LChar5(C1, C2, C3, C4, C5), LChar1(C6)
# define LChar7(C1, C2, C3, C4, C5, C6, C7)                     LChar6(C1, C2, C3, C4, C5, C6), LChar1(C7)
# define LChar8(C1, C2, C3, C4, C5, C6, C7, C8)                 LChar7(C1, C2, C3, C4, C5, C6, C7), LChar1(C8)

#endif /* !__JO_SGL_MACRO_H__ */

/*
** END OF FILE
*/
