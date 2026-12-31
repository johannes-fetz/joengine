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

/** @file sgl.h
 *  @author Johannes Fetz
 *
 *  @brief The names of the SGL for the games written with it (or with a version of the engine that was made on it): their
 *  calls (slPutPolygon(), slTranslate(), slSynch()...) and their data (PDATA, FIXED, ANGLE...) on the functions of the engine
 *  @bug No known bugs
 *
 *  @remarks In the makefile of the game: JO_COMPILE_WITH_SGL_MODULE = 1. jo.h then gives these names too. See the sample
 *  "demo - SGL names"
 *  @remarks The same source runs on the Saturn without the SGL, and on PC (see Documentation/pc.md). New code uses the functions
 *  of the engine: each name below says which one.
 *  @remarks A game that starts with ss_main() and slInitSystem() needs no other change: ss_main() is jo_main() here.
 *  @remarks What is approximated, and what can't work without the sound driver of the SGL: Documentation/porting.md
 *  @remarks The models (PDATA, ATTR, POLYGON) have the same structure in memory as jo_3d_mesh: nothing is converted, a call
 *  costs what the function of the engine costs.
 */

#ifndef __JO_SGL_H__
# define __JO_SGL_H__

# ifndef JO_COMPILE_WITH_SGL_SUPPORT
#  error "The names of the SGL: JO_COMPILE_WITH_SGL_MODULE = 1 in the makefile"
# endif

# include "jo.h"
# include "sgl_constants.h"

# ifdef __cplusplus
extern "C" {
# endif

/** @brief The program of the game */
# define ss_main                        jo_main

/*
** Types
*/

typedef unsigned char       Uint8;
typedef signed char         Sint8;
typedef unsigned short      Uint16;
typedef signed short        Sint16;
typedef unsigned int        Uint32;
typedef signed int          Sint32;
typedef float               Float32;
typedef int                 Bool;
/** @brief The same as jo_fixed and jo_angle */
typedef jo_fixed            FIXED;
typedef jo_angle            ANGLE;

enum
{
    X, Y, Z, XYZ, XYZS, XYZSS, XY = Z, S = XYZ, Sh = S, Sv = XYZS
};
# ifndef FALSE
#  define FALSE             (0)
#  define TRUE              (1)
# endif
# ifndef OFF
#  define OFF               (0)
#  define ON                (1)
# endif

typedef FIXED               VECTOR[XYZ];
typedef FIXED               POINT[XYZ];
typedef FIXED               MATRIX[XYZ + 1][XYZ];

# ifdef JO_COMPILE_WITH_3D_SUPPORT
/** @brief A polygon and its attributes: the ones of the engine, whose members have both names (see JO_3D_SGL_MEMBER()) */
typedef jo_3d_polygon       POLYGON;
typedef jo_3d_polygon_attribute ATTR;
# else
typedef struct
{
    VECTOR                  norm;
    Uint16                  Vertices[4];
}                           POLYGON;

typedef struct
{
    Uint8                   flag;           // Single_Plane, Dual_Plane
    Uint8                   sort;           // SORT_xxx | UseLight...
    Uint16                  texno;          // Sprite id (jo_sprite_add_tga()...)
    Uint16                  atrb;           // CL32KRGB | MESHon | CL_Gouraud...
    Uint16                  colno;
    Uint16                  gstb;
    Uint16                  dir;
}                           ATTR;
# endif

/** @brief A model: jo_3d_polygon_data (the mesh of the engine) */
typedef struct __jo_may_alias
{
    POINT                   *pntbl;
    Uint32                  nbPoint;
    POLYGON                 *pltbl;
    Uint32                  nbPolygon;
    ATTR                    *attbl;
}                           PDATA;

/** @brief A model with a normal for each point (see slPutPolygonX()) */
typedef struct __jo_may_alias
{
    POINT                   *pntbl;
    Uint32                  nbPoint;
    POLYGON                 *pltbl;
    Uint32                  nbPolygon;
    ATTR                    *attbl;
    VECTOR                  *vntbl;
}                           XPDATA;

/** @brief The attributes of a sprite: jo_vdp1_sprite_attribute */
typedef struct __jo_may_alias
{
    Uint16                  texno;
    Uint16                  atrb;
    Uint16                  colno;
    Uint16                  gstb;
    Uint16                  dir;
}                           SPR_ATTR;

/** @brief An object made of a model, placed, turned and scaled */
typedef struct obj
{
    PDATA                   *pat;
    FIXED                   pos[XYZ];
    ANGLE                   ang[XYZ];
    FIXED                   scl[XYZ];
    struct obj              *child;
    struct obj              *sibling;
}                           OBJECT;

/** @brief A texture of the table of the game (slInitSystem()): its size, its address in the VRAM of the VDP1 / 8, and its
 *  size as the VDP1 reads it: (Hsize / 8) << 8 | Vsize */
typedef struct __jo_may_alias
{
    Uint16                  Hsize;
    Uint16                  Vsize;
    Uint16                  CGadr;
    Uint16                  HVsize;
}                           TEXTURE;

typedef struct
{
    Uint16                  texno;
    Uint16                  cmode;
    void                    *pcsrc;
}                           PICTURE;

/** @brief A command of the VDP1 */
typedef struct
{
    Uint16                  CTRL;
    Uint16                  LINK;
    Uint16                  PMOD;
    Uint16                  COLR;
    Uint16                  SRCA;
    Uint16                  SIZE;
    Sint16                  XA;
    Sint16                  YA;
    Sint16                  XB;
    Sint16                  YB;
    Sint16                  XC;
    Sint16                  YC;
    Sint16                  XD;
    Sint16                  YD;
    Uint16                  GRDA;
    Uint16                  DMMY;
}                           SPRITE;

/** @brief The 4 colors of the gouraud shading of a polygon */
typedef Uint16              GOURAUDTBL[4];

/** @brief The rotation parameters of RBG0 */
typedef struct rdat
{
    FIXED                   XST;
    FIXED                   YST;
    FIXED                   ZST;
    FIXED                   DXST;
    FIXED                   DYST;
    FIXED                   DX;
    FIXED                   DY;
    FIXED                   MATA;
    FIXED                   MATB;
    FIXED                   MATC;
    FIXED                   MATD;
    FIXED                   MATE;
    FIXED                   MATF;
    Sint16                  PX;
    Sint16                  PY;
    Sint16                  PZ;
    Sint16                  dummy0;
    Sint16                  CX;
    Sint16                  CY;
    Sint16                  CZ;
    Sint16                  dummy1;
    FIXED                   MX;
    FIXED                   MY;
    FIXED                   KX;
    FIXED                   KY;
    Uint32                  KAST;
    Sint32                  DKAST;
    Sint32                  DKA;
}                           ROTSCROLL;

/** @brief The events: a list of functions called one after the other (slExecuteEvent()), each one with its memory */
# define EVENT_SIZE         (0x80)
# define WORK_SIZE          (0x40)

typedef struct work
{
    struct work             *next;
    Uint8                   user[WORK_SIZE - sizeof(void *)];
}                           WORK;

typedef struct evnt
{
    WORK                    *work;
    struct evnt             *next;
    struct evnt             *before;
    void                    (*exad)();
    Uint8                   user[EVENT_SIZE - 4 * sizeof(void *)];
}                           EVENT;

/** @brief A sound (slPCMOn()) */
typedef struct
{
    Uint8                   mode;           // _Mono or _Stereo, | _PCM16Bit or _PCM8Bit
    Uint8                   channel;        // 0 to 7
    Uint8                   level;          // 0 to 127
    Sint8                   pan;            // -128 (left) to 127 (right)
    Uint16                  pitch;          // 0: 44100 Hz (the pitch of the sound chip: octaves in the bits 11 to 14)
    Uint8                   eflevelR;
    Uint8                   efselectR;
    Uint8                   eflevelL;
    Uint8                   efselectL;
}                           PCM;

/** @brief The pads: a button is pressed when its bit is 0. The port 1 from Smpc_Peripheral[0], the port 2 from
 *  Smpc_Peripheral[15] */
typedef jo_peripheral           PerDigital;
typedef jo_peripheral_analog    PerAnalog;
typedef jo_peripheral_pointer   PerPoint;

typedef struct
{
    Uint8                   id;
    Uint8                   ext;
    Uint16                  data;
    Uint16                  push;
    Uint16                  pull;
    Uint8                   cond;
    Uint8                   code;
    Uint16                  dummy1;
    Uint32                  dummy2[3];
}                           PerKeyBoard;

typedef struct
{
    Uint16                  year;
    Uint8                   month;
    Uint8                   date;
    Uint8                   hour;
    Uint8                   minute;
    Uint8                   second;
    Uint8                   dummy;
}                           SmpcDateTime;

typedef struct
{
    Uint8                   cond;
    Uint8                   dummy1;
    Uint16                  dummy2;
    SmpcDateTime            rtc;
    Uint8                   ctg;
    Uint8                   area;
    Uint16                  system;
    Uint32                  smem;
}                           SmpcStatus;

PerDigital                  *__jo_sgl_peripherals(void);
int                         __jo_sgl_connected(const int port);
SmpcStatus                  *__jo_sgl_smpc_status(void);
# define Smpc_Peripheral    (__jo_sgl_peripherals())
# define Per_Connect1       (__jo_sgl_connected(0))
# define Per_Connect2       (__jo_sgl_connected(1))
/** @brief The date (BCD) and the memory of the console: read, or written by the game then set by slSetDateTime() and
 *  slSetSmpcMemory() (a game that uses the engine: jo_getdate(), jo_setdate()) */
# define Smpc_Status        (__jo_sgl_smpc_status())

/*
** Constants
*/

# define toFIXED(A)                     JO_FLOAT_TO_FIXED(A)
# define DEGtoANG(D)                    JO_DEG_TO_ANGLE(D)
# define RADtoANG(R)                    ((ANGLE)(65536.0 * (R) / (2 * 3.14159265358979)))
# define POStoFIXED(PX, PY, PZ)         {toFIXED(PX), toFIXED(PY), toFIXED(PZ)}
# define NORMAL(NX, NY, NZ)             {POStoFIXED(NX, NY, NZ)
# define VERTICES(A, B, C, D)           {A, B, C, D}}
# define C_RGB(R, G, B)                 (((B) & 0x1f) << 10 | ((G) & 0x1f) << 5 | ((R) & 0x1f) | 0x8000)
# define RGB(R, G, B)                   C_RGB(R, G, B)
/** @brief The current matrix, for the functions that take a matrix */
# define CURRENT                        (0)
# ifndef ORIGINAL
#  define ORIGINAL                      (0.99999)
# endif
# ifndef MAX
#  define MAX(A, B)                     JO_MAX(A, B)
#  define MIN(A, B)                     JO_MIN(A, B)
# endif
# ifndef ABS
#  define ABS(A)                        JO_ABS(A)
# endif
# define SLocate(COLUMN, LINE, PAGE)    ((PAGE) * Page + (LINE) * Line + (COLUMN))

/** @brief The attributes of a polygon, then of a sprite */
# define ATTRIBUTE(F, SORT, TEX, COLOR, GOURAUD, MODE, DIR, OPTION) \
    {(F), (SORT) | JO_VDP1_DIRECTION_OPTIONS(DIR) | (OPTION), (TEX), (MODE) | JO_VDP1_DIRECTION_DRAW_MODE(DIR), (COLOR), (GOURAUD), \
     JO_VDP1_DIRECTION_COMMAND(DIR)}
# define SPR_ATTRIBUTE(TEX, COLOR, GOURAUD, MODE, DIR) \
    {(TEX), (MODE) | JO_VDP1_DIRECTION_DRAW_MODE(DIR), (COLOR), (GOURAUD), JO_VDP1_DIRECTION_COMMAND(DIR) | ((DIR) & __JO_SGL_ZOOM_POINT)}
/** @brief The point of a sprite at its position: _ZmLT | sprNoflip (its top left corner)... its center without it */
# define __JO_SGL_ZOOM_POINT            (0xf00)

# define SORT_BFR           JO_3D_SORT_PREVIOUS
# define SORT_MIN           JO_3D_SORT_MIN
# define SORT_MAX           JO_3D_SORT_MAX
# define SORT_CEN           JO_3D_SORT_CENTER
# define Single_Plane       JO_3D_SINGLE_PLANE
# define Dual_Plane         JO_3D_DUAL_PLANE
# define UseTexture         JO_3D_USE_TEXTURE
# define UseLight           JO_3D_USE_LIGHT
# define UsePalette         JO_3D_USE_PALETTE
/** @brief The options that the engine applies to all the polygons by itself (cut by the near plane and by the window) or for the
 *  whole scene (jo_3d_set_fog()) */
# define UseNearClip        (0)
# define UseClip            (0)
# define UseDepth           (0)
/** @brief A light for each point: the polygons with CL_Gouraud drawn by slPutPolygonX() */
# define UseGouraud         (0)
# define No_Texture         (0)
# define No_Option          (0)
# define No_Gouraud         (0)
# define No_Palet           (0)
# define No_Window          JO_VDP1_NO_WINDOW
# define Window_In          JO_VDP1_WINDOW_IN
# define Window_Out         JO_VDP1_WINDOW_OUT
# define MESHoff            (0)
# define MESHon             JO_VDP1_MESH
# define ECdis              JO_VDP1_END_CODE_DISABLE
# define SPdis              JO_VDP1_TRANSPARENT_PIXEL_DISABLE
# define ECenb              (0)
# define SPenb              (0)
# define CL16Bnk            JO_VDP1_COLOR_MODE_16_BANK
# define CL16Look           JO_VDP1_COLOR_MODE_16_LOOKUP
# define CL32KRGB           JO_VDP1_COLOR_MODE_RGB
# define CL_Replace         JO_VDP1_COLOR_CALC_REPLACE
# define CL_Shadow          JO_VDP1_COLOR_CALC_SHADOW
# define CL_Half            JO_VDP1_COLOR_CALC_HALF_LUMINANCE
# define CL_Trans           JO_VDP1_COLOR_CALC_HALF_TRANSPARENT
# define CL_Gouraud         JO_VDP1_COLOR_CALC_GOURAUD
# define sprNoflip          JO_VDP1_SPRITE_NO_FLIP
# define sprHflip           JO_VDP1_SPRITE_H_FLIP
# define sprVflip           JO_VDP1_SPRITE_V_FLIP
# define sprHVflip          JO_VDP1_SPRITE_HV_FLIP
# define sprPolygon         JO_VDP1_POLYGON
# define sprPolyLine        JO_VDP1_POLYLINE
# define sprLine            JO_VDP1_LINE

/** @brief The buttons of Smpc_Peripheral[n].data */
# define PER_DGT_KR         JO_KEY_RIGHT
# define PER_DGT_KL         JO_KEY_LEFT
# define PER_DGT_KD         JO_KEY_DOWN
# define PER_DGT_KU         JO_KEY_UP
# define PER_DGT_ST         JO_KEY_START
# define PER_DGT_TA         JO_KEY_A
# define PER_DGT_TB         JO_KEY_B
# define PER_DGT_TC         JO_KEY_C
# define PER_DGT_TX         JO_KEY_X
# define PER_DGT_TY         JO_KEY_Y
# define PER_DGT_TZ         JO_KEY_Z
# define PER_DGT_TR         JO_KEY_R
# define PER_DGT_TL         JO_KEY_L

/*
** The frame
*/

/** @brief End of the image: the sprites and the 3D sent to the VDP1, the wait of the next frame, the pads read. For a game with
 *  its own main loop, or a loop in a callback (a menu, a pause). The callbacks of the engine aren't called
 *  (jo_core_run_frame() does) */
void                            slSynch(void);
/** @brief Start the engine (jo_core_init()), first
 *  @param mode Size of the screen (TV_320x224...): the ones with 352 or 704 pixels need JO_SCREEN_WIDTH = 352 or 704 in the makefile
 *  @param textures The table of the textures of the game, copied by it at SpriteVRAM + CGadr * 8, from 0x10000. JO_NULL: the
 *  textures are the sprites of the engine (jo_sprite_add_tga()...)
 *  @param frame Fields of an image: 1 for 60 images per second, 2 for 30...
 */
void                            slInitSystem(const Uint16 mode, TEXTURE * const textures, const Sint8 frame);
/** @brief The size of the screen (jo_core_set_screen_resolution()) */
void                            slSetTVMode(const Uint16 mode);
# define slSetScrTVMode(MODE)   slSetTVMode(MODE)
# define slSetSprTVMode(MODE)   slSetTVMode(MODE)
/** @brief Images shown when they are ready. The engine does it by itself: always from 2 fields per image, and at 1 field with
 *  JO_FRAMERATE_DYNAMIC = 1 in the makefile (not a choice of the game while it runs)
 *  @return TRUE if it is so now */
static __jo_force_inline Bool   slDynamicFrame(const Uint16 enabled)
{
    (void)enabled;
# ifdef JO_FRAMERATE_DYNAMIC
    return (TRUE);
# else
    return (jo_core_get_framerate() > 1);
# endif
}
/** @brief A function called at each VBLANK, in place of the last one, JO_NULL: none (one more: jo_core_add_vblank_callback()) */
void                            slIntFunction(void (* const function)(void));
/** @brief A function called by slSynch(), before it waits */
void                            slSynchFunction(void (* const function)(void));
static __jo_force_inline void   slInitSynch(void) {}
/** @brief A copy made at the next VBLANK
 *  @return FALSE: too many copies */
Bool                            slTransferEntry(void * const from, void * const to, const Uint16 size);
static __jo_force_inline Bool   slCheckSlave(void) { return (TRUE); }
static __jo_force_inline void   slNoOperation(void) {}

static __jo_force_inline void   slTVOn(void) { jo_core_tv_on(); }
static __jo_force_inline void   slTVOff(void) { jo_core_tv_off(); }

# ifdef JO_COMPILE_WITH_3D_SUPPORT

/*
** Matrices and camera (JO_COMPILE_WITH_3D_MODULE = 1 in the makefile, for the models too)
*/

void                            __jo_sgl_rotate(const int axis, const FIXED sine, const FIXED cosine);

static __jo_force_inline Bool   slPushMatrix(void) { jo_3d_push_matrix(); return (TRUE); }
static __jo_force_inline Bool   slPopMatrix(void) { jo_3d_pop_matrix(); return (TRUE); }
static __jo_force_inline void   slTranslate(const FIXED tx, const FIXED ty, const FIXED tz) { __jo_3d_translate(tx, ty, tz); }
static __jo_force_inline void   slRotX(const ANGLE angle) { __jo_3d_rotate(JO_3D_AXIS_X, angle); }
static __jo_force_inline void   slRotY(const ANGLE angle) { __jo_3d_rotate(JO_3D_AXIS_Y, angle); }
static __jo_force_inline void   slRotZ(const ANGLE angle) { __jo_3d_rotate(JO_3D_AXIS_Z, angle); }
static __jo_force_inline void   slScale(const FIXED sx, const FIXED sy, const FIXED sz) { __jo_3d_scale(sx, sy, sz); }
static __jo_force_inline void   slRotXSC(const FIXED sine, const FIXED cosine) { __jo_sgl_rotate(JO_3D_AXIS_X, sine, cosine); }
static __jo_force_inline void   slRotYSC(const FIXED sine, const FIXED cosine) { __jo_sgl_rotate(JO_3D_AXIS_Y, sine, cosine); }
static __jo_force_inline void   slRotZSC(const FIXED sine, const FIXED cosine) { __jo_sgl_rotate(JO_3D_AXIS_Z, sine, cosine); }
/** @brief Turn around an axis, a vector of length 1 (jo_3d_rotate_matrix_axis()) */
void                            slRotAX(const FIXED x, const FIXED y, const FIXED z, const ANGLE angle);
/** @brief Reset the matrices: at the start of the game */
void                            slInitMatrix(void);
void                            slUnitMatrix(MATRIX m);
/** @brief Only the axes, or only the position */
void                            slUnitAngle(MATRIX m);
void                            slUnitTranslate(MATRIX m);
Bool                            slPushUnitMatrix(void);
/** @brief The next matrix without a copy of the current one, then back */
Bool                            slIncMatrixPtr(void);
static __jo_force_inline Bool   slDecMatrixPtr(void) { return (slPopMatrix()); }
void                            slLoadMatrix(MATRIX m);
/** @brief The matrix before the last slPushMatrix() again */
Bool                            slCopyMatrix(void);
void                            slGetTranslate(FIXED * const position);
void                            slLoadTranslate(const FIXED x, const FIXED y, const FIXED z);
/** @brief Keep a matrix, for slRegistTranslate(): the current matrix moves to a point of this one */
void                            slRegistMatrix(MATRIX m);
void                            slRegistTranslate(const FIXED x, const FIXED y, const FIXED z);
void                            slInversMatrix(void);
void                            slTransposeMatrix(void);
void                            slMultiMatrix(MATRIX m);
static __jo_force_inline void   slLookAt(const FIXED * const camera, const FIXED * const target, const ANGLE angle) { __jo_3d_look_at(camera, target, angle); }
static __jo_force_inline void   slGetMatrix(MATRIX m) { jo_3d_get_matrix(&m[0][0]); }
static __jo_force_inline void   slPerspective(const ANGLE angle) { __jo_3d_set_perspective(angle); }
/** @brief The distance of the screen (pixels), instead of the angle of view */
void                            slSetScreenDist(const FIXED distance);
/** @brief Nothing is drawn nearer than the projection distance / 2^level (jo_3d_display_level()) */
static __jo_force_inline void   slZdspLevel(const Uint16 level) { jo_3d_display_level(level); }
static __jo_force_inline Bool   slWindow(const Sint16 left, const Sint16 top, const Sint16 right, const Sint16 bottom, const Sint16 z_limit,
                                         const Sint16 center_x, const Sint16 center_y)
{
    return (jo_3d_window(left, top, right, bottom, z_limit, center_x, center_y));
}
/** @brief The window of the next polygons (jo_3d_select_window()) */
enum
{
    winFar, winNear
};
static __jo_force_inline void   slCurWindow(const Uint8 window) { jo_3d_select_window(window == winNear ? JO_3D_NEAR_WINDOW : JO_3D_FAR_WINDOW); }
static __jo_force_inline Uint8  slSprWinNum(void) { return (__jo_vdp1_current_window == JO_3D_NEAR_WINDOW ? winNear : winFar); }
/** @brief The engine cuts by itself what is out of the window: these limits are not used */
static __jo_force_inline void   slFrameClipSize(const Sint16 width, const Sint16 height) { (void)width; (void)height; }
static __jo_force_inline void   slWindowClipLevel(const Sint32 level) { (void)level; }
static __jo_force_inline void   slNearClipFlag(const Uint32 enabled) { (void)enabled; }
# define slSetNearClipFlag(F)   slNearClipFlag(F)
static __jo_force_inline void   slDispPlaneLevel(const Sint32 level) { (void)level; }
static __jo_force_inline void   slLight(VECTOR light) { __jo_3d_light((const jo_pos3D_fixed *)light); }

/*
** Drawing
*/

/** @brief Draw a model (jo_3d_mesh_draw()) */
static __jo_force_inline Bool   slPutPolygon(PDATA * const model) { return (__jo_3d_draw((const jo_3d_polygon_data *)model)); }
/** @brief The same: the engine shares its work between the CPUs by itself, or with jo_3d_slave_mesh_draw() */
static __jo_force_inline Bool   slPutPolygonS(PDATA * const model) { return (slPutPolygon(model)); }
/** @brief Draw a model without perspective nor light
 *  @param model The model
 *  @param same_attribute 0: the first attribute for all the polygons, else each one has its own
 *  @return FALSE if it is not drawn */
Bool                            slDispPolygon(PDATA * const model, const Uint16 same_attribute);
/** @brief An object: placed, turned (X, Y, Z), scaled, drawn. The current matrix stays the one of the object (its children) */
Bool                            slPutObject(OBJECT * const object);

/** @brief A light computed for each point of the polygons with CL_Gouraud (slInitGouraud() first), from its normal
 *  @param model The model, with the normals of its points
 *  @param light Its direction, in the view */
void                            slPutPolygonX(XPDATA * const model, FIXED * const light);
/** @brief Memory for slPutPolygonX()
 *  @param tables A table for each polygon of an image
 *  @param count Polygons of an image at most
 *  @param address Their place in the VRAM of the VDP1 / 8, used only when the textures of the game are in its own table
 *  (slInitSystem()): the engine chooses else
 *  @param work A byte for each point of the biggest model
 */
void                            slInitGouraud(GOURAUDTBL * const tables, const Uint32 count, const Uint32 address, Uint8 * const work);
/** @brief Nothing to copy: slSynch() did it */
static __jo_force_inline void   slGouraudTblCopy(void) {}
/** @brief The 32 colors of the light of slPutPolygonX(), from the darkest one, or its brightest color */
void                            slSetGouraudTbl(Uint16 * const colors);
void                            slSetGouraudColor(const Uint16 color);
/** @brief The color of the light of the polygons with UseLight, and the darkest one */
void                            slSetFlatColor(const Uint16 color);
void                            slSetAmbient(const Uint16 color);
/** @brief A fog (jo_3d_set_fog(), JO_COMPILE_WITH_3D_FOG_MODULE = 1 in the makefile): from near, on 2^depth units. It goes to black or
 *  to white, from the last color of the table */
void                            slSetDepthLimit(const Uint32 near, const Uint16 depth, const Uint16 step);
void                            slSetDepthTbl(Uint16 * const colors, const Uint16 address, const Uint16 count);

# endif

bool                        __jo_vdp1_draw_sprite_4p(const jo_pos2D_fixed * const points, const jo_fixed z, const jo_vdp1_sprite_attribute * const attr);

/** @brief Draw a sprite (jo_sprite_draw3D())
 *  @param pos Its middle from the center of the screen, its depth, its scale (X, Y, Z, S; a scale below 0: as far as its depth)
 *  @param attr Its texture, its colors and its effects
 *  @param angle How much it is turned
 *  @return FALSE if it is not drawn
 */
Bool                            slDispSprite(FIXED * const pos, SPR_ATTR * const attr, const ANGLE angle);
/** @brief The same with 2 scales, or 2 sizes in pixels (X, Y, Z, Sh, Sv): below 0, the sprite is seen in a mirror */
Bool                            slDispSpriteHV(FIXED * const pos, SPR_ATTR * const attr, const ANGLE angle);
Bool                            slDispSpriteSZ(FIXED * const pos, SPR_ATTR * const attr, const ANGLE angle);
/** @brief A sprite in the 3D, that faces the camera (jo_3d_draw_billboard()) */
Bool                            slPutSprite(FIXED * const pos, SPR_ATTR * const attr, const ANGLE angle);
/** @brief A command of the VDP1 made by the game: its points from the center of the window */
Bool                            slSetSprite(SPRITE * const command, const FIXED depth);
/** @brief The last image drawn by the VDP1, made smaller (Saturn only: the PC version draws with the graphics card) */
void                            slGetFrameData(void * const image, const Uint16 width, const Uint16 height);
/** @brief Draw a sprite by its 4 corners
 *  @param corners The x and the y of each one
 *  @param depth Its depth, for the order of the drawing
 *  @param attr Its texture, its colors and its effects
 *  @return FALSE if it is not drawn
 */
static __jo_force_inline Bool   slDispSprite4P(const FIXED * const corners, const FIXED depth, const SPR_ATTR * const attr)
{
    return (__jo_vdp1_draw_sprite_4p((const jo_pos2D_fixed *)corners, depth, (const jo_vdp1_sprite_attribute *)attr));
}

/*
** Scroll screens
*/

/* The address of a table, a map, characters: anywhere in the VRAM of the VDP2, as with the SGL. The text of slPrint() and
 * jo_printf() is where the SGL has it: its characters at CGN01_RAM, its map at NBG0_MAP. */

/** @brief The screens displayed, together: NBG1ON | SPRON... The accesses to the VRAM are computed by the engine */
Bool                            slScrAutoDisp(const Uint32 screens);
/** @brief The same with the accesses of slScrCycleSet() */
void                            slScrDisp(const Uint32 screens);
void                            slScrCycleSet(const Uint32 a0, const Uint32 a1, const Uint32 b0, const Uint32 b1);
/** @brief The 4 banks are always separate */
static __jo_force_inline void   slVRAMMode(const Uint16 mode) { (void)mode; }
static __jo_force_inline void   slColRAMMode(const Uint16 mode) { jo_vdp2_set_color_ram_mode((jo_vdp2_color_ram_mode)mode); }
static __jo_force_inline Uint16 slGetHCount(void) { (void)JO_VDP2_EXTEN; return (JO_VDP2_HCNT); }
static __jo_force_inline Uint16 slGetVCount(void) { (void)JO_VDP2_EXTEN; return (JO_VDP2_VCNT); }
void                            slExtSignal(const Uint16 bits, const Uint16 mask);

/** @brief The color behind everything (its place in the video memory is chosen by the engine: address is not used), or one for each line */
static __jo_force_inline void   slBack1ColSet(void * const address, const Uint16 color) { (void)address; jo_set_default_background_color(color); }
void                            slBackColTable(void * const table);
void                            slLine1ColSet(void * const address, const Uint16 color);
void                            slLineColTable(void * const table);
void                            slLineColDisp(const Uint16 screens);

/** @brief In the functions of the layers: 0 to 3 for NBG0 to NBG3, 4 for RBG0 */
# define __JO_SGL_RBG0          (4)
void                            __jo_sgl_characters(const int layer, const Uint16 type, const Uint16 size);
void                            __jo_sgl_page(const int layer, void * const cells, void * const colors, const Uint16 type);
void                            __jo_sgl_plane(const int layer, const Uint16 size);
void                            __jo_sgl_map(const int layer, void * const a, void * const b, void * const c, void * const d);
void                            __jo_sgl_bitmap(const int layer, const Uint16 type, const Uint16 size, void * const bitmap);
void                            __jo_sgl_position(const int layer, const FIXED x, const FIXED y, const bool move);

/** @brief The colors of the characters (COL_TYPE_256...) and their size (CHAR_SIZE_1x1...) */
# define slCharNbg0(TYPE, SIZE) __jo_sgl_characters(0, TYPE, SIZE)
# define slCharNbg1(TYPE, SIZE) __jo_sgl_characters(1, TYPE, SIZE)
# define slCharNbg2(TYPE, SIZE) __jo_sgl_characters(2, TYPE, SIZE)
# define slCharNbg3(TYPE, SIZE) __jo_sgl_characters(3, TYPE, SIZE)
# define slCharRbg0(TYPE, SIZE) __jo_sgl_characters(__JO_SGL_RBG0, TYPE, SIZE)
/** @brief The characters, their colors in the color RAM, the format of the map (PNB_1WORD | CN_12BIT...) */
# define slPageNbg0(CELLS, COLORS, TYPE)    __jo_sgl_page(0, CELLS, COLORS, TYPE)
# define slPageNbg1(CELLS, COLORS, TYPE)    __jo_sgl_page(1, CELLS, COLORS, TYPE)
# define slPageNbg2(CELLS, COLORS, TYPE)    __jo_sgl_page(2, CELLS, COLORS, TYPE)
# define slPageNbg3(CELLS, COLORS, TYPE)    __jo_sgl_page(3, CELLS, COLORS, TYPE)
# define slPageRbg0(CELLS, COLORS, TYPE)    __jo_sgl_page(__JO_SGL_RBG0, CELLS, COLORS, TYPE)
# define slPlaneNbg0(SIZE)      __jo_sgl_plane(0, SIZE)
# define slPlaneNbg1(SIZE)      __jo_sgl_plane(1, SIZE)
# define slPlaneNbg2(SIZE)      __jo_sgl_plane(2, SIZE)
# define slPlaneNbg3(SIZE)      __jo_sgl_plane(3, SIZE)
# define slPlaneRA(SIZE)        __jo_sgl_plane(__JO_SGL_RBG0, SIZE)
void                            slPlaneRB(const Uint16 size);
# define slMapNbg0(A, B, C, D)  __jo_sgl_map(0, A, B, C, D)
# define slMapNbg1(A, B, C, D)  __jo_sgl_map(1, A, B, C, D)
# define slMapNbg2(A, B, C, D)  __jo_sgl_map(2, A, B, C, D)
# define slMapNbg3(A, B, C, D)  __jo_sgl_map(3, A, B, C, D)
# define slBitMapNbg0(TYPE, SIZE, BITMAP)   __jo_sgl_bitmap(0, TYPE, SIZE, BITMAP)
# define slBitMapNbg1(TYPE, SIZE, BITMAP)   __jo_sgl_bitmap(1, TYPE, SIZE, BITMAP)
# define slBitMapRbg0(TYPE, SIZE, BITMAP)   __jo_sgl_bitmap(__JO_SGL_RBG0, TYPE, SIZE, BITMAP)
void                            slBMPalette(const Uint16 screen, const Uint16 palette);
# define slBMPaletteNbg0(P)     slBMPalette(bmNBG0, P)
# define slBMPaletteNbg1(P)     slBMPalette(bmNBG1, P)
# define slBMPaletteRbg0(P)     slBMPalette(bmRBG0, P)

static __jo_force_inline void   slScrPosNbg0(const FIXED x, const FIXED y) { __jo_sgl_position(0, x, y, false); }
static __jo_force_inline void   slScrPosNbg1(const FIXED x, const FIXED y) { __jo_sgl_position(1, x, y, false); }
static __jo_force_inline void   slScrPosNbg2(const FIXED x, const FIXED y) { __jo_sgl_position(2, x, y, false); }
static __jo_force_inline void   slScrPosNbg3(const FIXED x, const FIXED y) { __jo_sgl_position(3, x, y, false); }
static __jo_force_inline void   slScrMoveNbg0(const FIXED x, const FIXED y) { __jo_sgl_position(0, x, y, true); }
static __jo_force_inline void   slScrMoveNbg1(const FIXED x, const FIXED y) { __jo_sgl_position(1, x, y, true); }
static __jo_force_inline void   slScrMoveNbg2(const FIXED x, const FIXED y) { __jo_sgl_position(2, x, y, true); }
static __jo_force_inline void   slScrMoveNbg3(const FIXED x, const FIXED y) { __jo_sgl_position(3, x, y, true); }
/** @brief toFIXED(0.5): twice bigger. slScrScaleNbg0(): toFIXED(2.0) */
static __jo_force_inline void   slZoomNbg0(const FIXED x, const FIXED y) { jo_vdp2_zoom_nbg0_fixed(x, y); }
static __jo_force_inline void   slZoomNbg1(const FIXED x, const FIXED y) { jo_vdp2_zoom_nbg1_fixed(x, y); }
static __jo_force_inline void   slScrScaleNbg0(const FIXED x, const FIXED y) { slZoomNbg0(jo_fixed_div(JO_FIXED_1, x), jo_fixed_div(JO_FIXED_1, y)); }
static __jo_force_inline void   slScrScaleNbg1(const FIXED x, const FIXED y) { slZoomNbg1(jo_fixed_div(JO_FIXED_1, x), jo_fixed_div(JO_FIXED_1, y)); }
/** @brief The limit of the reduction is set by the engine, from the zoom */
static __jo_force_inline void   slZoomMode(const Uint16 screen, const Uint16 mode) { (void)screen; (void)mode; }
# define slZoomModeNbg0(MODE)   slZoomMode(scnNBG0, MODE)
# define slZoomModeNbg1(MODE)   slZoomMode(scnNBG1, MODE)

/* RBG0, the screen that turns */

/** @brief The table of the rotation parameters (0x80 bytes for A, then for B), RBG_PARA_ADR without this call */
void                            slRparaInitSet(ROTSCROLL * const table);
/** @brief The rotation parameter of the next calls: RA or RB */
void                            slCurRpara(const Uint16 parameter);
/** @brief RA, RB, K_CHANGE (B where the coefficients of A say so), W_CHANGE (by the window) */
void                            slRparaMode(const Uint16 mode);
void                            slRparaReadCtrlRA(const Uint16 mode);
void                            slRparaReadCtrlRB(const Uint16 mode);
/** @brief The table of the perspective (128 KB) and its use (K_ON | K_DOT | K_FIX | K_2WORD...) */
void                            slMakeKtable(void * const table);
void                            slKtableRA(void * const table, const Uint16 mode);
void                            slKtableRB(void * const table, const Uint16 mode);
/** @brief RBG0 in the plane X, Y of the current matrix. After slScrMatConv(): seen by the camera, as the polygons */
void                            slScrMatSet(void);
void                            slScrMatConv(void);
/** @brief Without a matrix: the point of the picture seen at the center, this center on the screen, the zoom, the angle */
void                            slLookR(const FIXED x, const FIXED y);
void                            slDispCenterR(const FIXED x, const FIXED y);
void                            slZoomR(const FIXED x, const FIXED y);
static __jo_force_inline void   slScrScaleR(const FIXED x, const FIXED y) { slZoomR(jo_fixed_div(JO_FIXED_1, x), jo_fixed_div(JO_FIXED_1, y)); }
void                            slZrotR(const ANGLE angle);
/** @brief One map everywhere, or 16 (the numbers of their pages in the VRAM) */
void                            sl1MapRA(void * const map);
void                            sl1MapRB(void * const map);
void                            sl16MapRA(Uint8 * const pages);
void                            sl16MapRB(Uint8 * const pages);
/** @brief Outside of the maps: 0 the maps again, 1 a character (slOverPatRA()), 2 nothing, 3 nothing outside of 512 x 512 pixels */
void                            slOverRA(const Uint16 mode);
void                            slOverRB(const Uint16 mode);
void                            slOverPatRA(const Uint16 pattern);
void                            slOverPatRB(const Uint16 pattern);

/* What is in front, what is mixed (a screen: scnNBG0, scnSPR0...) */

void                            slPriority(const Sint16 screen, const Uint16 priority);
# define slPriorityNbg0(P)      slPriority(scnNBG0, P)
# define slPriorityNbg1(P)      slPriority(scnNBG1, P)
# define slPriorityNbg2(P)      slPriority(scnNBG2, P)
# define slPriorityNbg3(P)      slPriority(scnNBG3, P)
# define slPriorityRbg0(P)      slPriority(scnRBG0, P)
# define slPrioritySpr0(P)      slPriority(scnSPR0, P)
# define slPrioritySpr1(P)      slPriority(scnSPR1, P)
# define slPrioritySpr2(P)      slPriority(scnSPR2, P)
# define slPrioritySpr3(P)      slPriority(scnSPR3, P)
# define slPrioritySpr4(P)      slPriority(scnSPR4, P)
# define slPrioritySpr5(P)      slPriority(scnSPR5, P)
# define slPrioritySpr6(P)      slPriority(scnSPR6, P)
# define slPrioritySpr7(P)      slPriority(scnSPR7, P)
/** @brief CC_RATE or CC_ADD | CC_TOP or CC_2ND | the screens mixed (NBG0ON...), then the rate of each one (CLRate16_16...) */
void                            slColorCalc(const Uint16 mode);
void                            slColorCalcMode(const Uint16 mode);
void                            slColorCalcOn(const Uint16 screens);
void                            slColRate(const Sint16 screen, const Uint16 rate);
# define slColRateNbg0(R)       slColRate(scnNBG0, R)
# define slColRateNbg1(R)       slColRate(scnNBG1, R)
# define slColRateNbg2(R)       slColRate(scnNBG2, R)
# define slColRateNbg3(R)       slColRate(scnNBG3, R)
# define slColRateRbg0(R)       slColRate(scnRBG0, R)
# define slColRateLNCL(R)       slColRate(scnLNCL, R)
# define slColRateBACK(R)       slColRate(scnBACK, R)
# define slColRateSpr0(R)       slColRate(scnSPR0, R)
# define slColRateSpr1(R)       slColRate(scnSPR1, R)
# define slColRateSpr2(R)       slColRate(scnSPR2, R)
# define slColRateSpr3(R)       slColRate(scnSPR3, R)
# define slColRateSpr4(R)       slColRate(scnSPR4, R)
# define slColRateSpr5(R)       slColRate(scnSPR5, R)
# define slColRateSpr6(R)       slColRate(scnSPR6, R)
# define slColRateSpr7(R)       slColRate(scnSPR7, R)
/** @brief The blur of a screen (grdNBG0...) */
void                            slGradationOn(const Uint16 screen);
# define slGradationOff()       slGradationOn(OFF)
/** @brief The screens drawn without transparent pixels */
void                            slScrTransparent(const Uint16 screens);
/** @brief The colors added to the screens: the offset A or the B, -256 to 255 for each component */
void                            slColOffsetOn(const Uint16 screens);
void                            slColOffsetOff(const Uint16 screens);
void                            slColOffsetAUse(const Uint16 screens);
void                            slColOffsetBUse(const Uint16 screens);
void                            slColOffsetScrn(const Uint16 screens_a, const Uint16 screens_b);
void                            slColOffsetA(const Sint16 r, const Sint16 g, const Sint16 b);
void                            slColOffsetB(const Sint16 r, const Sint16 g, const Sint16 b);
void                            __jo_sgl_color_ram_offset(const int place, const Uint16 offset);
# define slColRAMOffsetNbg0(O)  __jo_sgl_color_ram_offset(0, O)
# define slColRAMOffsetNbg1(O)  __jo_sgl_color_ram_offset(1, O)
# define slColRAMOffsetNbg2(O)  __jo_sgl_color_ram_offset(2, O)
# define slColRAMOffsetNbg3(O)  __jo_sgl_color_ram_offset(3, O)
# define slColRAMOffsetRbg0(O)  __jo_sgl_color_ram_offset(4, O)
# define slColRAMOffsetSpr(O)   __jo_sgl_color_ram_offset(5, O)

/* The sprites and their pixels */

void                            slSpriteType(const Uint16 type);
void                            slSpriteColMode(const Uint16 mode);
void                            slSpriteWinMode(const Uint16 enabled);
void                            slSpriteCCalcCond(const Uint16 condition);
void                            slSpriteCCalcNum(const Uint16 number);
void                            slShadowOn(const Uint16 screens);
void                            slTpShadowMode(const Uint16 enabled);

/* Mosaic, windows, scroll of the lines */

void                            slScrMosaicOn(const Uint16 screens);
void                            slScrMosSize(const Uint16 width, const Uint16 height);
static __jo_force_inline void   slScrWindow0(const Uint16 left, const Uint16 top, const Uint16 right, const Uint16 bottom)
{
    jo_vdp2_set_window(JO_VDP2_WINDOW_0, left, top, right - left + 1, bottom - top + 1);
}
static __jo_force_inline void   slScrWindow1(const Uint16 left, const Uint16 top, const Uint16 right, const Uint16 bottom)
{
    jo_vdp2_set_window(JO_VDP2_WINDOW_1, left, top, right - left + 1, bottom - top + 1);
}
void                            slScrLineWindow0(void * const table);
void                            slScrLineWindow1(void * const table);
/** @brief win0_IN | win1_OUT | win_OR... for a screen (scnNBG0...) */
void                            slScrWindowMode(const Uint16 screen, const Uint16 mode);
# define slScrWindowModeNbg0(M) slScrWindowMode(scnNBG0, M)
# define slScrWindowModeNbg1(M) slScrWindowMode(scnNBG1, M)
# define slScrWindowModeNbg2(M) slScrWindowMode(scnNBG2, M)
# define slScrWindowModeNbg3(M) slScrWindowMode(scnNBG3, M)
# define slScrWindowModeRbg0(M) slScrWindowMode(scnRBG0, M)
# define slScrWindowModeSPR(M)  slScrWindowMode(scnSPR, M)
# define slScrWindowModeROT(M)  slScrWindowMode(scnROT, M)
# define slScrWindowModeCCAL(M) slScrWindowMode(scnCCAL, M)
void                            slLineScrollMode(const Uint16 screen, const Uint16 mode);
# define slLineScrollModeNbg0(M) slLineScrollMode(scnNBG0, M)
# define slLineScrollModeNbg1(M) slLineScrollMode(scnNBG1, M)
void                            slLineScrollTable0(void * const table);
void                            slLineScrollTable1(void * const table);
void                            slVCellTable(void * const table);

/* The special functions: for some characters, or some colors, of a screen */

void                            __jo_sgl_special_mode(const bool blend, const int layer, const Uint16 mode);
# define slSpecialPrioModeNbg0(M)   __jo_sgl_special_mode(false, 0, M)
# define slSpecialPrioModeNbg1(M)   __jo_sgl_special_mode(false, 1, M)
# define slSpecialPrioModeNbg2(M)   __jo_sgl_special_mode(false, 2, M)
# define slSpecialPrioModeNbg3(M)   __jo_sgl_special_mode(false, 3, M)
# define slSpecialPrioModeRbg0(M)   __jo_sgl_special_mode(false, 4, M)
# define slSpecialCCalcModeNbg0(M)  __jo_sgl_special_mode(true, 0, M)
# define slSpecialCCalcModeNbg1(M)  __jo_sgl_special_mode(true, 1, M)
# define slSpecialCCalcModeNbg2(M)  __jo_sgl_special_mode(true, 2, M)
# define slSpecialCCalcModeNbg3(M)  __jo_sgl_special_mode(true, 3, M)
# define slSpecialCCalcModeRbg0(M)  __jo_sgl_special_mode(true, 4, M)
void                            slSpecialFuncCodeA(const Uint16 colors);
void                            slSpecialFuncCodeB(const Uint16 colors);
void                            slSpecialFuncSelectB(const Uint16 screens);
void                            __jo_sgl_special_bit(const bool blend, const int screen, const Uint16 enabled);
# define slSpecialPrioBitN01(SCREEN, F)     __jo_sgl_special_bit(false, SCREEN, F)
# define slSpecialPrioBitScr(SCREEN, F)     __jo_sgl_special_bit(false, SCREEN, F)
# define slSpecialPrioBitRbg0(F)            __jo_sgl_special_bit(false, scnRBG0, F)
# define slSpecialPrioBitNbg0(F)            __jo_sgl_special_bit(false, scnNBG0, F)
# define slSpecialPrioBitNbg1(F)            __jo_sgl_special_bit(false, scnNBG1, F)
# define slSpecialPrioBitNbg2(F)            __jo_sgl_special_bit(false, scnNBG2, F)
# define slSpecialPrioBitNbg3(F)            __jo_sgl_special_bit(false, scnNBG3, F)
# define slSpecialPrioBitBMN0(F)            slSpecialPrioBitNbg0(F)
# define slSpecialPrioBitBMN1(F)            slSpecialPrioBitNbg1(F)
# define slSpecialPrioBitBMR0(F)            slSpecialPrioBitRbg0(F)
# define slSpecialCCalcBitN01(SCREEN, F)    __jo_sgl_special_bit(true, SCREEN, F)
# define slSpecialCCalcBitScr(SCREEN, F)    __jo_sgl_special_bit(true, SCREEN, F)
# define slSpecialCCalcBitRbg0(F)           __jo_sgl_special_bit(true, scnRBG0, F)
# define slSpecialCCalcBitNbg0(F)           __jo_sgl_special_bit(true, scnNBG0, F)
# define slSpecialCCalcBitNbg1(F)           __jo_sgl_special_bit(true, scnNBG1, F)
# define slSpecialCCalcBitNbg2(F)           __jo_sgl_special_bit(true, scnNBG2, F)
# define slSpecialCCalcBitNbg3(F)           __jo_sgl_special_bit(true, scnNBG3, F)
# define slSpecialCCalcBitBMN0(F)           slSpecialCCalcBitNbg0(F)
# define slSpecialCCalcBitBMN1(F)           slSpecialCCalcBitNbg1(F)
# define slSpecialCCalcBitBMR0(F)           slSpecialCCalcBitRbg0(F)

/*
** Drawing in a bitmap of 256 colors: from the point of slBitMapBase(), the center of the screen at the start. FALSE: out of it
*/

/** @param screen bmNBG0, bmNBG1 or bmRBG0
 *  @param size BM_512x256...
 *  @param bitmap The start of a bank of the VRAM */
Bool                            slInitBitMap(const Uint16 screen, const Uint16 size, void * const bitmap);
# define slInitBitMapNbg0(SIZE, BITMAP)     slInitBitMap(bmNBG0, SIZE, BITMAP)
# define slInitBitMapNbg1(SIZE, BITMAP)     slInitBitMap(bmNBG1, SIZE, BITMAP)
# define slInitBitMapRbg0(SIZE, BITMAP)     slInitBitMap(bmRBG0, SIZE, BITMAP)
void                            slBitMapBase(const Sint16 x, const Sint16 y);
Sint8                           *slLocateBitMap(const Sint16 x, const Sint16 y);
void                            slClearBitMap(const Sint8 color);
Bool                            slBMPset(const Sint16 x, const Sint16 y, const Sint8 color);
Sint8                           slBMPoint(const Sint16 x, const Sint16 y);
void                            slBMCircle(const Sint16 x, const Sint16 y, const Sint16 radius, const Sint8 color);
Bool                            slBMLine(const Sint16 x1, const Sint16 y1, const Sint16 x2, const Sint16 y2, const Sint8 color);
Bool                            slBMBox(const Sint16 x1, const Sint16 y1, const Sint16 x2, const Sint16 y2, const Sint8 color);
Bool                            slBMBoxFill(const Sint16 x1, const Sint16 y1, const Sint16 x2, const Sint16 y2, const Sint8 color);
/** @brief A rectangle to a buffer, from it, from it without its color 0: x2 and y2 are after its last pixel */
Bool                            slBMGet(const Sint16 x1, const Sint16 y1, const Sint16 x2, const Sint16 y2, Sint8 * const pixels);
Bool                            slBMPut(const Sint16 x1, const Sint16 y1, const Sint16 x2, const Sint16 y2, Sint8 * const pixels);
Bool                            slBMSprPut(const Sint16 x1, const Sint16 y1, const Sint16 x2, const Sint16 y2, Sint8 * const pixels);

/*
** Text
*/

/** @brief The screen of the text: scnNBG0 (the text of the engine, jo_printf()), or another one whose maps and characters
 *  (slScrAscSet()) are in the VRAM */
void                            slCurScrn(const Uint16 screen);
void                            slCurColor(const Uint16 color);
/** @brief A place of the text: for the functions below */
void                            *slLocate(const Uint16 column, const Uint16 line);
/** @brief A cell of a map in the VRAM */
void                            *slLocateNbg(const Uint16 column, const Uint16 line, const Uint16 screen);
# define slLocateNbg0(X, Y)     slLocateNbg(X, Y, scnNBG0)
# define slLocateNbg1(X, Y)     slLocateNbg(X, Y, scnNBG1)
# define slLocateNbg2(X, Y)     slLocateNbg(X, Y, scnNBG2)
# define slLocateNbg3(X, Y)     slLocateNbg(X, Y, scnNBG3)
void                            *slLocatePage(const Uint16 column, const Uint16 line, const Uint16 page);
void                            slPrint(char * const text, void * const place);
void                            slDispHex(const Uint32 value, void * const place);
void                            slPrintHex(const Uint32 value, void * const place);
void                            slPrintFX(const FIXED value, void * const place);
void                            slPrintMatrix(MATRIX m, void * const place);
/** @brief The characters of the text (128, of 256 colors) to a place of the VRAM */
void                            slScrAscSet(void * const characters);
/** @brief A font of 1 bit per pixel to characters of 256 colors
 *  @param font The font
 *  @param characters Where the characters are written
 *  @param count Number of characters
 *  @param color Color of the pixels */
void                            setASC_1to8(Uint8 * const font, void * const characters, const Uint32 count, const Uint8 color);
/** @brief A font of 1 bit per pixel to characters of 16 colors
 *  @param font The font
 *  @param characters Where the characters are written
 *  @param count Number of characters
 *  @param color Color of the pixels
 *  @param skip Bytes not written after each character */
void                            setASC_1to4(Uint8 * const font, void * const characters, const Uint32 count, const Uint8 color, const Sint32 skip);
/** @brief Characters of 16 colors to characters of 256 colors, color added to each pixel that is not 0 */
void                            setASC_4to8(Uint8 * const from, void * const characters, const Uint32 count, const Uint8 color);
# define SGL_ASCII_CG           (__jo_sgl_ascii())
Uint8                           *__jo_sgl_ascii(void);
/** @brief Write a map in the VRAM from its commands: a map of big repeated parts in a few bytes
 *  @param commands The commands (Fill(), BlockInc(), Skip()..., in jo/sgl_macro.h), until End()
 *  @param place The first cell in the VRAM: a map of cells of 2 bytes (PNB_1WORD), 64 on a line
 */
void                            slExtendScroll(const Uint8 *commands, void * const place);
/** @brief A bar of the time used in the image, at a column of the screen, and without it */
void                            set_vbar(const Uint16 column);
void                            reset_vbar(const Uint16 column);

/*
** Mathematics
*/

static __jo_force_inline FIXED  slSin(const ANGLE angle) { return (jo_sin_angle(angle)); }
static __jo_force_inline FIXED  slCos(const ANGLE angle) { return (jo_cos_angle(angle)); }
static __jo_force_inline FIXED  slTan(const ANGLE angle) { return (jo_tan_angle(angle)); }
/** @brief The angle of the direction (x, y) */
static __jo_force_inline ANGLE  slAtan(const FIXED x, const FIXED y) { return (jo_atan2_fixed(y, x)); }
static __jo_force_inline FIXED  slMulFX(const FIXED a, const FIXED b) { return (jo_fixed_mult(a, b)); }
/** @brief b / a: the divisor first */
static __jo_force_inline FIXED  slDivFX(const FIXED a, const FIXED b) { return (jo_fixed_div(b, a)); }
static __jo_force_inline FIXED  slSquartFX(const FIXED value) { return (jo_fixed_sqrt(value)); }
static __jo_force_inline Uint32 slSquart(const Uint32 value) { return (jo_sqrt(value)); }
FIXED                           slInnerProduct(VECTOR a, VECTOR b);
/** @brief A point in the view, by the current matrix. The result: its depth */
FIXED                           slCalcPoint(const FIXED x, const FIXED y, const FIXED z, FIXED * const result);
/** @brief The same for a direction */
FIXED                           slCalcVector(VECTOR vector, VECTOR result);
/** @brief Where a point is on the screen (pixels from its center, jo_3d_point_to_screen()). The result: its depth */
FIXED                           slConvert3Dto2DFX(FIXED * const point, FIXED * const place);
FIXED                           slConvert3Dto2D(FIXED * const point, Sint32 * const place);
/** @brief Is a sphere on the screen (jo_3d_is_bounding_sphere_seen())?
 *  @return Its depth, -1: too near, -2: out of the screen */
FIXED                           slCheckOnScreen(FIXED * const center, const FIXED radius);
FIXED                           slCheckOnScreen0(const FIXED radius);
/** @brief The normal of 3 points in the order of a polygon, toward its front (Rev: its back) */
void                            slNormalVector(VECTOR a, VECTOR b, VECTOR c, VECTOR normal);
void                            slRevNormalVector(VECTOR a, VECTOR b, VECTOR c, VECTOR normal);
/** @brief The distance of 2 balls that touch, below 0 if they don't */
FIXED                           slBallCollision(FIXED * const center1, const FIXED radius1, FIXED * const center2, const FIXED radius2);
/** @brief A point of a curve, from a (time 0) to d (time 1.0) */
void                            slBezier(VECTOR a, VECTOR b, VECTOR c, VECTOR d, const FIXED time, VECTOR result);
/** @brief A number in the decimal digits of an hexadecimal one (100: 0x100), and back */
Uint32                          slHex2Dec(Uint32 value);
Uint32                          slDec2Hex(Uint32 value);
/** @brief An angle in degrees */
static __jo_force_inline FIXED  slAng2FX(const ANGLE angle) { return ((FIXED)((Uint32)(Uint16)angle * 360)); }
static __jo_force_inline Uint16 slAng2Hex(const ANGLE angle) { return ((Uint16)((Uint32)slAng2FX(angle) >> 16)); }
static __jo_force_inline Uint16 slAng2Dec(const ANGLE angle) { return ((Uint16)slHex2Dec(slAng2Hex(angle))); }
/** @brief A number from 0 to 1 (toFIXED(1.0) excluded) */
static __jo_force_inline FIXED  slRandom(void) { return (jo_random(JO_FIXED_1) - 1); }

/*
** Memory and slave CPU
*/

static __jo_force_inline void   slDMACopy(const void * const from, void * const to, const Uint32 size) { jo_dma_copy(from, to, size); }
/** @brief Nothing to wait for: jo_dma_copy() has finished when it returns */
static __jo_force_inline void   slDMAWait(void) {}
static __jo_force_inline Bool   slDMAStatus(void) { return (FALSE); }
/** @brief A copy with its steps
 *  @param from What is copied
 *  @param to Where
 *  @param size Bytes
 *  @param mode Sinc_Dinc_Byte (from + 1, to + 1), Sfix_Dinc_Long (a fill)... */
void                            slDMAXCopy(const void * const from, void * const to, const Uint32 size, const Uint16 mode);
# define DMA_ScuMemCopy(TO, FROM, SIZE)     jo_dma_copy(FROM, TO, SIZE)
# define DMA_CpuMemCopy1(TO, FROM, COUNT)   jo_dma_copy(FROM, TO, COUNT)
# define DMA_CpuMemCopy2(TO, FROM, COUNT)   jo_dma_copy(FROM, TO, (COUNT) * 2)
# define DMA_CpuMemCopy4(TO, FROM, COUNT)   jo_dma_copy(FROM, TO, (COUNT) * 4)
# define DMA_CpuMemCopy16(TO, FROM, COUNT)  jo_dma_copy(FROM, TO, (COUNT) * 16)
# define DMA_ScuResult()                    (0)
# define DMA_CpuResult()                    (0)
static __jo_force_inline void   slCashPurge(void) { jo_cpu_cache_purge(); }

# ifdef JO_COMPILE_WITH_DUAL_CPU_SUPPORT
static void                 (*__jo_sgl_slave_function)(void *) __attribute__((unused));
static void                 *__jo_sgl_slave_parameter __attribute__((unused));

static __attribute__((unused)) void __jo_sgl_slave_job(void)
{
    __jo_sgl_slave_function(__jo_sgl_slave_parameter);
}

/** @brief Run a function on the slave CPU (jo_core_exec_on_slave()), one at a time: it waits for the last one */
static __jo_force_inline void   slSlaveFunc(void (* const function)(void *), void * const parameter)
{
    jo_core_wait_for_slave();
    __jo_sgl_slave_function = function;
    __jo_sgl_slave_parameter = parameter;
    jo_core_exec_on_slave(__jo_sgl_slave_job);
}
# endif

/*
** Events
*/

/** @brief 64 events (EventBuf) and 256 works */
void                            slInitEvent(void);
/** @brief Memory of 128 bytes, not in the list. JO_NULL: none left */
EVENT                           *slGetEvent(void);
void                            slReturnEvent(EVENT * const event);
/** @brief A function called at each slExecuteEvent(), with its event: after the others, or after one of them */
EVENT                           *slSetEvent(void (*function)());
EVENT                           *slSetEventNext(EVENT * const event, void (*function)());
/** @brief Out of the list, its memory and its works given back. In its own function too */
void                            slCloseEvent(EVENT * const event);
void                            slExecuteEvent(void);
/** @brief Memory of 64 bytes, for event->work (and the next ones, work->next) */
WORK                            *slGetWork(void);
void                            slReturnWork(WORK * const work);

/*
** Sound (JO_COMPILE_WITH_AUDIO_MODULE = 1 in the makefile)
*/

/** @brief The sound driver of the engine is started by slInitSystem() or jo_core_init(): the one of the SGL is not used */
static __jo_force_inline void   slInitSound(const void * const program, const Uint32 program_size, const void * const map, const Uint32 map_size)
{
    (void)program;
    (void)program_size;
    (void)map;
    (void)map_size;
}
static __jo_force_inline void   slSndFlush(void) {}
static __jo_force_inline void   slWaitSound(void * const address) { (void)address; }
/** @brief Play a sound
 *  @return Its channel, below 0: not played */
Sint8                           slPCMOn(PCM * const pcm, void * const data, const Uint32 size);
Bool                            slPCMOff(PCM * const pcm);
/** @brief Its level and its pitch while it plays */
Bool                            slPCMParmChange(PCM * const pcm);
Bool                            slPCMStat(PCM * const pcm);
/** @brief A free channel, -1: none */
Sint8                           slSndPCMNum(const Uint8 mode);
Bool                            slSndVolume(const Uint8 volume);
/** @brief The level of the tracks of the CD (their pan is not used) */
Bool                            slCDDAOn(const Uint8 left, const Uint8 right, const Sint8 pan_left, const Sint8 pan_right);
Bool                            slCDDAOff(void);
/* The sequences (the music and the effects of the tone banks) are played by the sound driver of the SGL, which is not here:
 * nothing is played, FALSE. The music: jo_audio_play_music(), jo_audio_play_song() or a track of the CD */
static __jo_force_inline Bool   __jo_sgl_no_sequence(void) { return (FALSE); }
# define __JO_SGL_NO_SEQUENCE   (0xff)
# define slBGMOn(SONG, PRIORITY, VOLUME, RATE)              __jo_sgl_no_sequence()
# define slBGMPause()                                       __jo_sgl_no_sequence()
# define slBGMCont()                                        __jo_sgl_no_sequence()
# define slBGMOff()                                         __jo_sgl_no_sequence()
# define slBGMFade(VOLUME, RATE)                            __jo_sgl_no_sequence()
# define slBGMTempo(TEMPO)                                  __jo_sgl_no_sequence()
# define slBGMStat()                                        __jo_sgl_no_sequence()
# define slSequenceOn(SOUND, PRIORITY, VOLUME, PAN)         ((Uint8)(__JO_SGL_NO_SEQUENCE + __jo_sgl_no_sequence()))
# define slSequenceOff(NUMBER)                              __jo_sgl_no_sequence()
# define slSequenceFade(NUMBER, VOLUME, RATE)               __jo_sgl_no_sequence()
# define slSequenceTempo(NUMBER, TEMPO)                     __jo_sgl_no_sequence()
# define slSequencePause(NUMBER)                            __jo_sgl_no_sequence()
# define slSequenceCont(NUMBER)                             __jo_sgl_no_sequence()
# define slSequencePan(NUMBER, PAN)                         __jo_sgl_no_sequence()
# define slSequenceReset(NUMBER)                            __jo_sgl_no_sequence()
# define slSequenceStat(NUMBER)                             __jo_sgl_no_sequence()
# define slSndSeqNum()                                      ((Uint8)(__JO_SGL_NO_SEQUENCE + __jo_sgl_no_sequence()))
# define slSndMapChange(MAP)                                ((void *)(__SIZE_TYPE__)__jo_sgl_no_sequence())
# define slSndEffect(NUMBER)                                __jo_sgl_no_sequence()
# define slSndMixChange(BANK, NUMBER)                       __jo_sgl_no_sequence()
# define slSndMixParmChange(NUMBER, LEVEL, PAN)             __jo_sgl_no_sequence()
# define slSoundRequest(...)                                (__jo_sgl_no_sequence() - 1)
/** @brief They stop the sequences only: nothing plays */
static __jo_force_inline Bool   slSoundAllOff(void) { return (TRUE); }
static __jo_force_inline Bool   slSoundAllPause(void) { return (TRUE); }
static __jo_force_inline Bool   slSoundAllCont(void) { return (TRUE); }
static __jo_force_inline Bool   slDSPOff(void) { return (TRUE); }

/*
** SMPC and pads: read by the engine at each image
*/

static __jo_force_inline void   slInitPeripheral(void) {}
static __jo_force_inline Bool   slSetResultBuffer(Uint8 * const buffer, PerDigital * const pads, const Uint16 size)
{
    (void)buffer;
    (void)pads;
    (void)size;
    return (TRUE);
}
static __jo_force_inline Bool   slCheckIntBackSet(void) { return (FALSE); }
static __jo_force_inline Bool   slIntBackCancel(void) { return (TRUE); }
/** @brief How the engine asks the pads doesn't change: the values are only kept */
Uint8                           __jo_sgl_kept(const int place);
Bool                            __jo_sgl_keep(const int place, const Uint8 value);
# define slGetOptimize()        __jo_sgl_kept(0)
# define slSetOptimize(V)       __jo_sgl_keep(0, V)
# define slGetPortMode1()       __jo_sgl_kept(1)
# define slSetPortMode1(V)      __jo_sgl_keep(1, V)
# define slGetPortMode2()       __jo_sgl_kept(2)
# define slSetPortMode2(V)      __jo_sgl_keep(2, V)
# define slGetSoundEffect()     __jo_sgl_kept(3)
# define slSetSoundEffect(V)    ((void)__jo_sgl_keep(3, V))
# define slGetSoundOutput()     __jo_sgl_kept(4)
# define slSetSoundOutput(V)    ((void)__jo_sgl_keep(4, V))
# define slGetHelpWindow()      __jo_sgl_kept(5)
# define slSetHelpWindow(V)     ((void)__jo_sgl_keep(5, V))
/** @brief The language of the console. The one of slSetLanguage() goes to its memory with slSetSmpcMemory() */
Uint8                           slGetLanguage(void);
# define slSetLanguage(V)       ((void)__jo_sgl_keep(6, V))
/** @brief The pins of a port, for a device of the game (0: port 1, 1: port 2) */
Uint8                           __jo_sgl_port(const int port, const int function);
Bool                            __jo_sgl_set_port(const int port, const int function, const Uint8 value);
# define slGetPortData1()       __jo_sgl_port(0, 0)
# define slGetPortData2()       __jo_sgl_port(1, 0)
# define slSetPortData1(V)      ((void)__jo_sgl_set_port(0, 0, V))
# define slSetPortData2(V)      ((void)__jo_sgl_set_port(1, 0, V))
# define slGetPortDir1()        __jo_sgl_port(0, 1)
# define slGetPortDir2()        __jo_sgl_port(1, 1)
# define slSetPortDir1(V)       __jo_sgl_set_port(0, 1, V)
# define slSetPortDir2(V)       __jo_sgl_set_port(1, 1, V)
# define slGetPortSelect1()     __jo_sgl_port(0, 2)
# define slGetPortSelect2()     __jo_sgl_port(1, 2)
# define slSetPortSelect1(V)    __jo_sgl_set_port(0, 2, V)
# define slSetPortSelect2(V)    __jo_sgl_set_port(1, 2, V)
# define slGetPortExt1()        __jo_sgl_port(0, 3)
# define slGetPortExt2()        __jo_sgl_port(1, 3)
# define slSetPortExt1(V)       __jo_sgl_set_port(0, 3, V)
# define slSetPortExt2(V)       __jo_sgl_set_port(1, 3, V)
/** @brief SMPC_RES_ON while the reset button is pressed */
Uint8                           slCheckReset(void);
static __jo_force_inline Bool   slClearReset(void) { return (TRUE); }
/** @brief A command of the SMPC. The CPUs, the sound and the CD are started and stopped by the engine: nothing for these ones */
Bool                            slRequestCommand(const Uint8 command, const Uint8 wait);
# define slMasterOn()           slRequestCommand(SMPC_MSHON, SMPC_NO_WAIT)
# define slSlaveOn()            slRequestCommand(SMPC_SSHON, SMPC_NO_WAIT)
# define slSlaveOff()           slRequestCommand(SMPC_SSHOFF, SMPC_NO_WAIT)
# define slSoundOn()            slRequestCommand(SMPC_SNDON, SMPC_NO_WAIT)
# define slSoundOff()           slRequestCommand(SMPC_SNDOFF, SMPC_NO_WAIT)
# define slCDOn()               slRequestCommand(SMPC_CDON, SMPC_NO_WAIT)
# define slCDOff()              slRequestCommand(SMPC_CDOFF, SMPC_NO_WAIT)
# define slSystemReset()        slRequestCommand(SMPC_SYSRES, SMPC_NO_WAIT)
# define slClockChange352()     slRequestCommand(SMPC_CKC352, SMPC_NO_WAIT)
# define slClockChange320()     slRequestCommand(SMPC_CKC320, SMPC_NO_WAIT)
# define slNMIRequest()         slRequestCommand(SMPC_NMIREQ, SMPC_NO_WAIT)
# define slResetEnable()        slRequestCommand(SMPC_RESENA, SMPC_NO_WAIT)
# define slResetDisable()       slRequestCommand(SMPC_RESDIS, SMPC_NO_WAIT)
# define slGetStatus()          slRequestCommand(SMPC_GETSTS, SMPC_NO_WAIT)
# define slGetPeripheral()      slRequestCommand(SMPC_GETPER, SMPC_NO_WAIT)
# define slSetSmpcMemory()      slRequestCommand(SMPC_SETMEM, SMPC_NO_WAIT)
# define slSetDateTime()        slRequestCommand(SMPC_SETTIM, SMPC_NO_WAIT)
# define slMasterOnWait()       slRequestCommand(SMPC_MSHON, SMPC_WAIT)
# define slSlaveOnWait()        slRequestCommand(SMPC_SSHON, SMPC_WAIT)
# define slSlaveOffWait()       slRequestCommand(SMPC_SSHOFF, SMPC_WAIT)
# define slSoundOnWait()        slRequestCommand(SMPC_SNDON, SMPC_WAIT)
# define slSoundOffWait()       slRequestCommand(SMPC_SNDOFF, SMPC_WAIT)
# define slCDOnWait()           slRequestCommand(SMPC_CDON, SMPC_WAIT)
# define slCDOffWait()          slRequestCommand(SMPC_CDOFF, SMPC_WAIT)
# define slNMIRequestWait()     slRequestCommand(SMPC_NMIREQ, SMPC_WAIT)
# define slResetEnableWait()    slRequestCommand(SMPC_RESENA, SMPC_WAIT)
# define slResetDisableWait()   slRequestCommand(SMPC_RESDIS, SMPC_WAIT)
# define slSetSmpcMemoryWait()  slRequestCommand(SMPC_SETMEM, SMPC_WAIT)
# define slSetDateTimeWait()    slRequestCommand(SMPC_SETTIM, SMPC_WAIT)

# ifdef __cplusplus
}
# endif

#endif /* !__JO_SGL_H__ */

/*
** END OF FILE
*/
