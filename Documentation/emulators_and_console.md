# Emulators and the console: the differences

A game that is right in an emulator can be slow, wrong or frozen on a Saturn. This page lists the differences found while testing the engine
on a real console, with what to do for each one.

**How it was checked.** The console is a European (PAL) Saturn. Its programs run from a Saroo cartridge, or from another disc emulator for the
cases reported by users. The emulator is Mednafen 1.29.0 unless another one is named; a later version can behave differently. The last column
says how sure each line is:

- **measured**: numbers noted on the console;
- **seen**: the wrong picture, or the crash, was seen on the console and is gone with the rule;
- **reported**: seen by a user of the engine;
- **not checked**: read in a manual or in the source of the emulator, never compared with a console.

## 1. Crashes and freezes

| Case | Emulator | Console | What to do | |
|---|---|---|---|---|
| The end of a list of the DMA of the SCU (indirect mode) read in its status register (0x25FE007C, "in operation"), then other lists | Works | The console freezes after some images, even its reset button: 30 KB look finished after 40 us, they take 800. The same list started 4 times is not enough to freeze it: the exact step is not known | Read the "waiting" bit too: with both, the status is right until the end (`JO_SCU_DMA_STATUS_BUSY()`). Or clear the "DMA end" bit of the level in the interrupt status (`JO_SCU_IST`) before the start, and wait for it | seen |
| List of the DMA of the SCU that is not on a multiple of its size (rounded up to a power of 2) | Works | The console freezes | Align it. `JO_DEBUG` stops on this error for the lists of the engine | seen |
| Lists of the DMA of the SCU started at each HBLANK, one after the other in the memory (24 bytes each: not aligned) | Works | The console freezes | The same aligned list at each HBLANK is right. Direct mode too: less than 1 % of the CPU for 4 to 32 bytes | seen |
| DMA of level 2 started while level 1 runs | Works | Forbidden by the manual. No problem in 8 copies in direct mode | Check level 1 before starting level 2 | seen |
| Unaligned read, illegal instruction, jump in the void | Depends on the emulator | The game stops in the BIOS, without a message | `JO_DEBUG = 1`: the engine shows an error screen with the registers | not checked |

## 2. Wrong pictures (VDP2)

The emulator does not check when and where the VDP2 may read its memory: it shows the right picture in all these cases. More details:
[vdp2_memory.md](vdp2_memory.md).

| Case | Console | What to do | |
|---|---|---|---|
| Maps in the banks A1 and B1 in the same image, the map of RBG0 included | The same cell is repeated on the whole line ("DDDD" in the place of a text), or a plane disappears, or a column of 8 pixels out of 2 is wrong | Maps in 2 banks at most: A0 or B0, and A1 or B1. `JO_DEBUG` stops on this error | seen |
| Depths of RBG1 (one per line) in the color RAM | RBG1 is not displayed, or shows vertical bands | Put them in the VRAM: the color RAM is only for the depths per pixel of RBG0 | seen |
| 320 depths loaded in the color RAM during each HBLANK | The first 40 pixels of each line are wrong: the copy goes on in the image | 160 depths per line at most | seen |
| Too many reads of the planes for the time of a bank | Not shown by the emulator | Let the engine set the cycle patterns (`jo_set_displayed_screens()`), look at a new combination of planes on a console | not checked |

## 3. Writing in the memory that is being displayed

| Case | Emulator | Console | What to do | |
|---|---|---|---|---|
| A bank of depths read for each pixel, written while the image is displayed | 6 ms, right picture | 19 ms, the CPU waits, the picture is cut along a diagonal | Write in the VBLANK only | measured |
| The same writes, in the VBLANK, by the slave CPU | 1.6 ms | 2.4 ms: 1.5 times longer. The reason is not known | Keep a margin of 50 %, or look at the line counter and stop before the end | measured |
| The same, while the main CPU reads the CD | Ends in time | Ended up to 213 lines too late | The same: look at the line counter | measured |
| Writes of 32 bits (CPU or DMA) in the VRAM of the VDP2 during the display, with accesses of the CPU that are not free in the 2 halves of a bank (cycle patterns of A0 and A1, or B0 and B1) | All the words are written | Up to 1 word out of 3 is wrong. 16 bits writes are right, and so are the writes in the VBLANK | The engine only keeps the accesses that are free in both halves. A program that writes the cycle patterns itself has to do the same | measured |
| Textures copied in the VRAM of the VDP1 while it draws (a video) | Nothing | The VDP1 stops during the copy: the bottom of the image is black at 60 images per second | Copy with the DMA of the SCU, by small parts, or draw every 2 VBLANK | reported, then seen |
| Length of the VBLANK | The same | With 240 lines displayed: 73 lines in PAL (4.7 ms), 23 in NTSC (1.5 ms) | A copy that fits in PAL can be too long in NTSC: test both | measured in PAL |

## 4. Speed of the CPUs

Mednafen is faster than the console: 28 % more in a test of pure computation. 43 cases were measured, in cycles. The ones not in this table
are right within a few percent.

| Case | Emulator | Console | |
|---|---|---|---|
| 32 bits product (`mul.l`, `dmuls.l`), its result read at once | 4 | **7** | measured |
| 16 bits product (`muls.w`), its result read at once | 2 | **4** | measured |
| Fixed point product 16.16 | 6 | **11** | measured |
| Three products added | 13 | **24** | measured |
| `mac.l`, data in the cache | 2 | **4** | measured |
| Code out of the cache, per instruction | 1 | **1.9** | measured |
| Read of 32 bits in the VRAM of the VDP1 | 29 | **46** | measured |
| Read of 32 bits in the VRAM of the VDP2 | 41 | 46 | measured |
| Write of 32 bits in the VRAM of the VDP2 | 5.9 | 7 | measured |
| 4 reads in a line of the high work RAM that is not in the cache | 12 | 13 | measured |

- **The code out of the cache is the first reason in a 3D game**: 10 to 23 % more work for the CPUs. The products are only 2 to 6 %. The
  emulator counts the misses of the code only for some commercial games. An unrolled loop can win there and lose on the console: keep the hot
  loops small.
- Leave 3 instructions between a product and the read of its result, or add products with `mac.l` (`jo_fixed_dot()`).
- Never read the VRAM of the VDP1 again: keep a copy in the RAM.
- **For a test version only**: `JO_GAME_PRODUCT_NUMBER = T-37401G` in the makefile makes Mednafen count the misses of the code, and
  `T-15006G` the VDP1 slowed by the writes in its VRAM. Remove them from the game you release.

The DMA of the SCU from the high work RAM to the VDP2 in the VBLANK takes the same time in both (measured): 661 us for 32 KB, 89 us for 4 KB, the 3 levels
alike. During the display it is 10 times slower on the console: 958 us for 4 KB (89 to 392 in the emulator). Parts of 4 bytes, a source or a target
on a multiple of 2, a CPU that reads the VDP2 meanwhile, 2 levels (1 and 2) at each HBLANK in direct mode: right on the console.

A DMA of the SCU at each HBLANK slows the CPUs more on the console too: a work takes 25 % longer with 160 values per line and 63 % with 320, for
16 and 30 % in the emulator (measured).

## 5. Speed of the VDP1

The time of the VDP1 was not compared case by case. Read in the source of the emulator or in the manuals, and not checked on a console:

- the lines of a texture that are skipped when it is reduced are free in the emulator. On the console, a reduced line is said to be up to twice
  as long without the high speed shrink (`jo_3d_set_high_speed_shrink()`);
- the pixels out of the screen are almost free in the emulator;
- the gouraud shading costs almost nothing in the emulator;
- a gouraud color over the maximum stays at the maximum in the emulator. It is said to wrap around to dark on the console: keep it at most 1.0
  on light textures.

So a game close to the limit of the VDP1 in the emulator can be late on a console: keep a margin.

## 6. CD

| Case | Emulator | Console | What to do | |
|---|---|---|---|---|
| Speed of the reads | The one of a real drive | 1.3 to 2.3 times faster from a Saroo cartridge. A real drive was not measured | Do not count on a speed: load ahead, wait for the end | measured |
| Music and readings with a disc emulator (Satiator, unknown devices) | Right | Some missions without music, or a stop of about one second | Test on the devices of your players: each one has its own CD block | reported |

## 7. Other emulators

- **Yabause and the emulators made from it**: the `sleep` instruction of the SH-2 goes wrong after an interruption, the slave CPU never works
  again. The engine does not use it by default. The BIOS they emulate accepts games that stay black on a console.
- **The bit MEM4MB of the sound chip** is ignored by Mednafen and followed by Yabause and Kronos: without it, no sound above 256 KB. The engine
  sets it.
- **Speed**: most of the other emulators are faster than a Saturn. A game at full speed there tells nothing about a console.

## 8. Before a release

1. Play the game in Mednafen in PAL and in NTSC, with `JO_DEBUG = 1` at least once.
2. Keep 25 % of the CPU time free in the emulator (50 % for the copies in the VBLANK).
3. Then a real console: the heaviest places, each combination of planes of the VDP2, each loading, each music.
4. When the console is wrong and the emulator is right, look first at sections 1 to 3 of this page.

Something else seen on your console? Tell it: https://github.com/johannes-fetz/joengine/issues
