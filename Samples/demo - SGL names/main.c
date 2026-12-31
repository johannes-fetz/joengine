/*
** A game written with the SGL, on the Jo Engine: the same calls, the same data, without the library, on the Saturn and on PC.
**
** 1. In the makefile: JO_COMPILE_WITH_SGL_MODULE = 1
** 2. #include <jo/jo.h>: it gives slPutPolygon(), slSynch(), PDATA... too, in place of the headers of the SGL
** 3. The game keeps its ss_main() (or its jo_main()), its slInitSystem() and its own loop with slSynch()
**
** The functions of the engine work beside: here the textures are read from the CD by jo_sprite_add_tga(), and the number of a
** texture in the models is the id of its sprite. Documentation/porting.md says what is close and what is not there.
**
** Three pages, changed by A and C: a scene in 3D, sprites, the console (its date, its language, its pad)
*/

#include <jo/jo.h>

#define CRATE_SIZE          (16.0)
#define FLOOR_TILES         (8)
#define FLOOR_TILE_SIZE     (toFIXED(24.0))
#define CAMERA_DISTANCE     (toFIXED(130.0))
#define CAMERA_HEIGHT       (toFIXED(-60.0))
#define CAMERA_SPEED        (DEGtoANG(1.0))
#define SPRITE_COUNT        (12)
#define RING_RADIUS         (toFIXED(70.0))
#define RING_DEPTH          (toFIXED(200.0))
#define PAGE_COUNT          (3)
#define TEXT_COLUMN         (2)
#define BUTTONS             (13)

/* The textures, in the order of make_textures() */
enum
{
    CRATE_TEXTURE,
    STONE_TEXTURE
};

/*
** The models: the tables that the tools of the SGL wrote
*/

static POINT                crate_points[] =
{
    POStoFIXED(-CRATE_SIZE, -CRATE_SIZE, -CRATE_SIZE), POStoFIXED(CRATE_SIZE, -CRATE_SIZE, -CRATE_SIZE),
    POStoFIXED(CRATE_SIZE, CRATE_SIZE, -CRATE_SIZE), POStoFIXED(-CRATE_SIZE, CRATE_SIZE, -CRATE_SIZE),
    POStoFIXED(-CRATE_SIZE, -CRATE_SIZE, CRATE_SIZE), POStoFIXED(CRATE_SIZE, -CRATE_SIZE, CRATE_SIZE),
    POStoFIXED(CRATE_SIZE, CRATE_SIZE, CRATE_SIZE), POStoFIXED(-CRATE_SIZE, CRATE_SIZE, CRATE_SIZE)
};

/* (no face under it: it is never seen) */
static POLYGON              crate_polygons[] =
{
    NORMAL(0.0, 0.0, -1.0), VERTICES(0, 1, 2, 3),
    NORMAL(1.0, 0.0, 0.0), VERTICES(1, 5, 6, 2),
    NORMAL(0.0, 0.0, 1.0), VERTICES(5, 4, 7, 6),
    NORMAL(-1.0, 0.0, 0.0), VERTICES(4, 0, 3, 7),
    NORMAL(0.0, -1.0, 0.0), VERTICES(4, 5, 1, 0)
};

#define CRATE_FACE          ATTRIBUTE(Single_Plane, SORT_CEN, CRATE_TEXTURE, No_Palet, No_Gouraud, CL32KRGB | CL_Gouraud, sprNoflip, UseLight)

static ATTR                 crate_attributes[] = {CRATE_FACE, CRATE_FACE, CRATE_FACE, CRATE_FACE, CRATE_FACE};

static PDATA                crate = {crate_points, sizeof(crate_points) / sizeof(POINT), crate_polygons, sizeof(crate_polygons) / sizeof(POLYGON), crate_attributes};

static POINT                floor_points[(FLOOR_TILES + 1) * (FLOOR_TILES + 1)];
static POLYGON              floor_polygons[FLOOR_TILES * FLOOR_TILES];
static ATTR                 floor_attributes[FLOOR_TILES * FLOOR_TILES];
static PDATA                ground = {floor_points, sizeof(floor_points) / sizeof(POINT), floor_polygons, sizeof(floor_polygons) / sizeof(POLYGON), floor_attributes};

/* The crates on the floor: x, z, their turn */
static const struct
{
    FIXED                   x;
    FIXED                   z;
    ANGLE                   turn;
}                           crates[] =
{
    {toFIXED(0.0), toFIXED(0.0), DEGtoANG(20.0)}, {toFIXED(-48.0), toFIXED(30.0), DEGtoANG(-35.0)}, {toFIXED(44.0), toFIXED(-36.0), DEGtoANG(50.0)}
};

static VECTOR               light = {toFIXED(-0.45), toFIXED(0.77), toFIXED(0.45)};

static void                 make_textures(void)
{
    jo_sprite_add_tga(JO_ROOT_DIR, "CRATE.TGA", JO_COLOR_Transparent);
    jo_sprite_add_tga(JO_ROOT_DIR, "STONE.TGA", JO_COLOR_Transparent);
}

static void                 make_floor(void)
{
    static const ATTR       stone = ATTRIBUTE(Single_Plane, SORT_MAX, STONE_TEXTURE, No_Palet, No_Gouraud, CL32KRGB, sprNoflip, No_Option);
    POLYGON                 *polygon = floor_polygons;
    FIXED                   *point;
    int                     x;
    int                     z;

    for (z = 0; z <= FLOOR_TILES; ++z)
        for (x = 0; x <= FLOOR_TILES; ++x)
        {
            point = floor_points[z * (FLOOR_TILES + 1) + x];
            point[X] = (x - FLOOR_TILES / 2) * FLOOR_TILE_SIZE;
            point[Y] = 0;
            point[Z] = (FLOOR_TILES / 2 - z) * FLOOR_TILE_SIZE;
        }
    for (z = 0; z < FLOOR_TILES; ++z)
        for (x = 0; x < FLOOR_TILES; ++x, ++polygon)
        {
            polygon->norm[Y] = toFIXED(-1.0);
            polygon->Vertices[0] = (Uint16)(z * (FLOOR_TILES + 1) + x);
            polygon->Vertices[1] = (Uint16)(polygon->Vertices[0] + 1);
            polygon->Vertices[2] = (Uint16)(polygon->Vertices[1] + FLOOR_TILES + 1);
            polygon->Vertices[3] = (Uint16)(polygon->Vertices[0] + FLOOR_TILES + 1);
            floor_attributes[z * FLOOR_TILES + x] = stone;
        }
}

/*
** Page 1: models with the matrices, a camera, a light
*/

static void                 draw_scene(const Uint16 pad)
{
    static ANGLE            turn = 0;
    static FIXED            camera[XYZ] = {0, CAMERA_HEIGHT, 0};
    static FIXED            target[XYZ] = {0, toFIXED(-CRATE_SIZE), 0};
    int                     i;

    if (!(pad & PER_DGT_KL))
        turn += CAMERA_SPEED;
    else if (!(pad & PER_DGT_KR))
        turn -= CAMERA_SPEED;
    else
        turn += CAMERA_SPEED / 4;
    camera[X] = slMulFX(slSin(turn), CAMERA_DISTANCE);
    camera[Z] = -slMulFX(slCos(turn), CAMERA_DISTANCE);
    slPushMatrix();
    {
        slLookAt(camera, target, 0);
        slLight(light);
        slPutPolygon(&ground);
        for (i = 0; i < (int)(sizeof(crates) / sizeof(*crates)); ++i)
        {
            slPushMatrix();
            {
                slTranslate(crates[i].x, toFIXED(-CRATE_SIZE), crates[i].z);
                slRotY(crates[i].turn);
                slPutPolygon(&crate);
            }
            slPopMatrix();
        }
    }
    slPopMatrix();
    slPrint("slPutPolygon  slLookAt  slLight", slLocate(TEXT_COLUMN, 3));
    slPrint("Left, right: turn", slLocate(TEXT_COLUMN, 26));
}

/*
** Page 2: sprites placed on the screen, turned, scaled
*/

static void                 draw_sprites(void)
{
    static ANGLE            turn = 0;
    SPR_ATTR                attr = SPR_ATTRIBUTE(CRATE_TEXTURE, No_Palet, No_Gouraud, CL32KRGB, sprNoflip);
    FIXED                   pos[XYZS];
    ANGLE                   angle;
    int                     i;

    turn += CAMERA_SPEED;
    for (i = 0; i < SPRITE_COUNT; ++i)
    {
        angle = turn + (ANGLE)(DEGtoANG(360.0 / SPRITE_COUNT) * i);
        pos[X] = slMulFX(slCos(angle), RING_RADIUS);
        pos[Y] = slMulFX(slSin(angle), RING_RADIUS);
        pos[Z] = RING_DEPTH;
        pos[S] = toFIXED(0.4);
        slDispSprite(pos, &attr, angle);
    }
    pos[X] = 0;
    pos[Y] = 0;
    pos[S] = toFIXED(0.75) + slSin(turn * 2) / 4;
    slDispSprite(pos, &attr, 0);
    slPrint("slDispSprite", slLocate(TEXT_COLUMN, 3));
}

/*
** Page 3: the console
*/

static void                 show_console(const Uint16 pad)
{
    static char * const     languages[] = {"English", "Deutsch", "French", "Espanol", "Italiano", "Japanese"};
    static char * const     names[BUTTONS] = {"Right", "Left", "Down", "Up", "Start", "A", "C", "B", "R", "X", "Y", "Z", "L"};
    static const Uint16     buttons[BUTTONS] = {PER_DGT_KR, PER_DGT_KL, PER_DGT_KD, PER_DGT_KU, PER_DGT_ST, PER_DGT_TA, PER_DGT_TC, PER_DGT_TB,
                                                PER_DGT_TR, PER_DGT_TX, PER_DGT_TY, PER_DGT_TZ, PER_DGT_TL};
    const SmpcDateTime      * const date = &Smpc_Status->rtc;
    int                     i;

    slPrint("Smpc_Status->rtc  slGetLanguage", slLocate(TEXT_COLUMN, 3));
    slPrint("Year", slLocate(TEXT_COLUMN, 6));
    slPrintHex(date->year, slLocate(TEXT_COLUMN + 8, 6));
    slPrint("Month", slLocate(TEXT_COLUMN, 7));
    slPrintHex(slHex2Dec(date->month & 0x0f), slLocate(TEXT_COLUMN + 8, 7));
    slPrint("Day", slLocate(TEXT_COLUMN, 8));
    slPrintHex(date->date, slLocate(TEXT_COLUMN + 8, 8));
    slPrint("Time", slLocate(TEXT_COLUMN, 9));
    slDispHex((Uint32)date->hour << 16 | date->minute << 8 | date->second, slLocate(TEXT_COLUMN + 8, 9));
    slPrint(languages[slGetLanguage() <= SMPC_JAPAN ? slGetLanguage() : SMPC_ENGLISH], slLocate(TEXT_COLUMN, 11));
    slPrint("Smpc_Peripheral", slLocate(TEXT_COLUMN, 14));
    for (i = 0; i < BUTTONS; ++i)
        slPrint(pad & buttons[i] ? "     " : names[i], slLocate((Uint16)(TEXT_COLUMN + i % 4 * 8), (Uint16)(16 + i / 4)));
}

static void                 clear_text(void)
{
    Uint16                  line;

    for (line = 0; line < 28; ++line)
        slPrint("                                        ", slLocate(0, line));
}

void                        ss_main(void)
{
    static char * const     titles[PAGE_COUNT] = {"1/3 Models", "2/3 Sprites", "3/3 The console"};
    Uint16                  pad;
    int                     page = 0;

    slInitSystem(TV_320x224, JO_NULL, 2);
    slBack1ColSet((void *)BACK_CRAM, C_RGB(4, 5, 7));
    make_textures();
    make_floor();
    slPerspective(DEGtoANG(75.0));
    slTVOn();
    while (TRUE)
    {
        pad = Smpc_Peripheral[0].push;
        if (!(pad & PER_DGT_TA) || !(pad & PER_DGT_TC))
        {
            page = (page + (pad & PER_DGT_TA ? 1 : PAGE_COUNT - 1)) % PAGE_COUNT;
            clear_text();
        }
        pad = Smpc_Peripheral[0].data;
        slPrint(titles[page], slLocate(TEXT_COLUMN, 1));
        slPrint("A, C: page", slLocate(TEXT_COLUMN + 26, 1));
        if (page == 0)
            draw_scene(pad);
        else if (page == 1)
            draw_sprites();
        else
            show_console(pad);
        slSynch();
    }
}

/*
** END OF FILE
*/
